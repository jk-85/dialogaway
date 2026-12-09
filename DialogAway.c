/* DialogAway - MIT license. Native Win32, no CRT required for portable build. */
#ifdef DIALOGAWAY_MINI_WINAPI
#include "miniwin.h"
#else
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <oleauto.h>
#ifdef _MSC_VER
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"oleaut32.lib")
#endif
#endif
#include <stddef.h>

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define MAX_RULES 64
#define MAX_SEEN 256
#define MAX_MESSAGE 4096
#define MAGIC 0x59415744UL
#define VERSION 2
#define DEFAULT_DELAY 250
#define MAX_DELAY 600000
#define ICON_ID 101
#define ID_PICK 100
#define ID_REMOVE 101
#define ID_PAUSE 102
#define ID_DETAILS 103
#define ID_LIST 104
#define ID_SHOW 105
#define ID_EXIT 106
#define ID_DELAY 107
#define ID_APPLY 108
#define ID_AUTOSTART 109
#define WM_TRAY (WM_APP+1)
#define TIMER_SCAN 1
#define PICK_HOTKEY 1
#define CLICK_INTERVAL 50
#define CLIENT_W 328
#define COMPACT_H 188
#define EXPANDED_H 350
#define MAIN_STYLE (WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX)

/* SDK-free entry point uses these instead of a C runtime. */
#if defined(DIALOGAWAY_MINI_WINAPI) && !defined(DIALOGAWAY_HOST_TEST)
void *memset(void *dst,int value,size_t n) { volatile unsigned char *p=dst; while(n--) *p++=(unsigned char)value; return dst; }
void *memcpy(void *dst,const void *src,size_t n) { volatile unsigned char *d=dst; const volatile unsigned char *s=src; while(n--) *d++=*s++; return dst; }
#else
#include <string.h>
#endif

typedef struct {
    WCHAR exe[MAX_PATH];
    WCHAR windowClass[256];
    WCHAR title[512];
    WCHAR buttonClass[256];
    WCHAR buttonText[512];
    WCHAR message[MAX_MESSAGE];
    int controlId;
} Rule;
typedef struct { DWORD magic,version,count,paused; } Header;
typedef struct { HWND dialog,button; DWORD pid, since; int rule; BOOL done; } Seen;
typedef struct { WCHAR *dest; unsigned length; BOOL ok; } MessageScan;
typedef struct { const Rule *rule; HWND button; int matches; BOOL ok; } ButtonScan;
static Rule rules[MAX_RULES], candidate, backup;
static int ruleCount=0;
static BOOL paused=FALSE, picking=FALSE, storageOK=TRUE, trayAdded=FALSE, scanning=FALSE, editing=FALSE;
static HWND mainWindow, listBox, details, statusLabel, pickButton, removeButton, pauseButton, detailsButton, detailsLabel, actionLabel;
static BOOL expanded=FALSE;
static HINSTANCE instance;
static HICON appIcon, smallIcon;
static HWND delayEdit, applyButton, autostartCheck;
static HFONT guiFont;
static DWORD delayMs=DEFAULT_DELAY;
static HANDLE mutexHandle;
static UINT taskbarCreated, showMessage;
static WCHAR rulesPath[MAX_PATH], tempPath[MAX_PATH], lastAction[1024];
static WCHAR displayedStatus[160], displayedAction[1024];
static WCHAR messageBuffer[MAX_MESSAGE], textBuffer[MAX_MESSAGE+2048], processBuffer[MAX_PATH];
static Seen oldSeen[MAX_SEEN], newSeen[MAX_SEEN];
static int oldCount,newCount;
static DWORD clicks, failures, scanTick;
static void clearPending(void) { int i,j=0; for(i=0;i<oldCount;i++) if(oldSeen[i].done) oldSeen[j++]=oldSeen[i]; oldCount=j; }

static unsigned length(const WCHAR *s) { unsigned i=0; while(s[i]) ++i; return i; }
static BOOL terminated(const WCHAR *s,unsigned cap) { unsigned i; for(i=0;i<cap;i++) if(!s[i]) return TRUE; return FALSE; }
static BOOL eq(const WCHAR *a,const WCHAR *b) { while(*a && *a==*b) { ++a; ++b; } return *a==*b; }
static BOOL prefix(const WCHAR *s,const WCHAR *p) { while(*p) if(*s++!=*p++) return FALSE; return TRUE; }
static BOOL eqi(const WCHAR *a,const WCHAR *b) { return CompareStringOrdinal(a,-1,b,-1,TRUE)==CSTR_EQUAL; }
static void append(WCHAR *d,unsigned cap,const WCHAR *s) { unsigned i=length(d); while(*s && i+1<cap) d[i++]=*s++; d[i]=0; }
static void copy(WCHAR *d,unsigned cap,const WCHAR *s) { d[0]=0; append(d,cap,s); }
static void appendNum(WCHAR *d,unsigned cap,DWORD n) { WCHAR t[16]; unsigned i=15; t[i]=0; do {t[--i]=(WCHAR)(L'0'+n%10); n/=10;} while(n); append(d,cap,t+i); }
static const WCHAR *baseName(const WCHAR *p) { const WCHAR *b=p; while(*p) { if(*p==L'\\'||*p==L'/') b=p+1; ++p; } return b; }
#include "qt_uia.h"
static void errorBox(const WCHAR *s) { MessageBoxW(mainWindow,s,L"DialogAway",MB_OK|MB_ICONERROR); }
static void setStatus(const WCHAR *s) { if(statusLabel&&!eq(displayedStatus,s)) {SetWindowTextW(statusLabel,s);copy(displayedStatus,COUNT(displayedStatus),s);} }
/* Opt-in per-user logon startup. The registry is the source of truth;
   no change to the portable rules format is necessary. */
#define STARTUP_OFF 0
#define STARTUP_ON 1
#define STARTUP_UNKNOWN (-1)
static const WCHAR runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR runName[]=L"DialogAway";
static BOOL startupCommand(WCHAR *command,unsigned cap) {
    WCHAR path[MAX_PATH]; DWORD n=GetModuleFileNameW(NULL,path,COUNT(path));
    if(!n||n>=COUNT(path)||n+length(L"\"\" --tray")>=cap||n+length(L"\"\" --tray")>=260)return FALSE;
    copy(command,cap,L"\"");append(command,cap,path);append(command,cap,L"\" --tray");return TRUE;
}
static int startupValue(HKEY key,const WCHAR *expected) {
    WCHAR value[MAX_PATH+16];DWORD type=0,size=sizeof(value);LONG rc;
    rc=RegQueryValueExW(key,runName,NULL,&type,(unsigned char*)value,&size);
    if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_MORE_DATA)return STARTUP_OFF;
    if(rc!=ERROR_SUCCESS)return STARTUP_UNKNOWN;
    if(type!=REG_SZ||size<sizeof(WCHAR)||size>sizeof(value)||size%sizeof(WCHAR)||value[size/sizeof(WCHAR)-1]!=0||!terminated(value,size/sizeof(WCHAR)))return STARTUP_OFF;
    if(length(value)+1!=size/sizeof(WCHAR))return STARTUP_OFF;
    return eqi(value,expected)?STARTUP_ON:STARTUP_OFF;
}
static int getAutostart(void) {
    HKEY key; LONG rc; int result;WCHAR expected[MAX_PATH+16];
    if(!startupCommand(expected,COUNT(expected)))return STARTUP_UNKNOWN;
    rc=RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_QUERY_VALUE,&key);
    if(rc==ERROR_FILE_NOT_FOUND)return STARTUP_OFF;
    if(rc!=ERROR_SUCCESS)return STARTUP_UNKNOWN;
    result=startupValue(key,expected);RegCloseKey(key);return result;
}
static BOOL setAutostart(BOOL enabled) {
    HKEY key; LONG rc; int current; WCHAR command[MAX_PATH+16];
    if(!startupCommand(command,COUNT(command)))return FALSE;
    if(enabled) {
        rc=RegCreateKeyExW(HKEY_CURRENT_USER,runKey,0,NULL,REG_OPTION_NON_VOLATILE,KEY_SET_VALUE,NULL,&key,NULL);
        if(rc!=ERROR_SUCCESS)return FALSE;
        rc=RegSetValueExW(key,runName,0,REG_SZ,(const unsigned char*)command,(length(command)+1)*sizeof(WCHAR));
    } else {
        rc=RegOpenKeyExW(HKEY_CURRENT_USER,runKey,0,KEY_QUERY_VALUE|KEY_SET_VALUE,&key);
        if(rc==ERROR_FILE_NOT_FOUND)return TRUE;
        if(rc!=ERROR_SUCCESS)return FALSE;
        /* Do not remove a startup entry pointing at another installation. */
        current=startupValue(key,command);
        if(current==STARTUP_UNKNOWN){RegCloseKey(key);return FALSE;}
        rc=current==STARTUP_ON?RegDeleteValueW(key,runName):ERROR_SUCCESS;
        if(rc==ERROR_FILE_NOT_FOUND)rc=ERROR_SUCCESS;
    }
    RegCloseKey(key);return rc==ERROR_SUCCESS;
}
static void refreshAutostart(void) {
    int state;if(!autostartCheck)return;state=getAutostart();
    SendMessageW(autostartCheck,BM_SETCHECK,state==STARTUP_ON?BST_CHECKED:BST_UNCHECKED,0);
    EnableWindow(autostartCheck,state!=STARTUP_UNKNOWN);
}
static void applyAutostart(void) {
    BOOL enabled=SendMessageW(autostartCheck,BM_GETCHECK,0,0)==BST_CHECKED;
    BOOL wasEditing=editing;editing=TRUE;
    if(!setAutostart(enabled)||getAutostart()!=(enabled?STARTUP_ON:STARTUP_OFF)) {
        refreshAutostart();errorBox(L"Could not change the Windows autostart setting. Check your user account permissions.");
    }
    refreshAutostart();editing=wasEditing;
}
static BOOL readClass(HWND h,WCHAR *s,unsigned cap) { int n=GetClassNameW(h,s,(int)cap); return n>0 && n<(int)cap-1; }
static BOOL readTitle(HWND h,WCHAR *s,unsigned cap) { int n=GetWindowTextW(h,s,(int)cap); return n>0 && n<(int)cap-1; }
static BOOL readControl(HWND h,WCHAR *s,unsigned cap) {
    DWORD_PTR n=0; s[0]=0;
    if(!SendMessageTimeoutW(h,WM_GETTEXT,(WPARAM)cap,(LPARAM)s,SMTO_BLOCK|SMTO_ABORTIFHUNG,80,&n)) return FALSE;
    return n<cap-1 && terminated(s,cap);
}
static BOOL processPath(HWND h,WCHAR *s,DWORD *pidOut) {
    DWORD pid=0,n=MAX_PATH; HANDLE p; BOOL ok;
    GetWindowThreadProcessId(h,&pid);
    if(!pid || pid==GetCurrentProcessId()) return FALSE;
    p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid); if(!p) return FALSE;
    ok=QueryFullProcessImageNameW(p,0,s,&n); CloseHandle(p);
    if(pidOut) *pidOut=pid;
    return ok && n>0 && n<MAX_PATH;
}
static BOOL isButton(HWND h,const WCHAR *cls) {
    if(eq(cls,L"Button")) { LONG type=GetWindowLongW(h,GWL_STYLE)&15; return type==0||type==1||type==11||type==12||type==13||type==14||type==15; }
    return prefix(cls,L"WindowsForms10.BUTTON.") || eq(cls,L"TButton");
}
static BOOL CALLBACK collectMessage(HWND h,LPARAM param) {
    MessageScan *m=(MessageScan*)param; WCHAR cls[256], t[1024]; unsigned n; LONG style;
    if(!IsWindowVisible(h) || !readClass(h,cls,COUNT(cls))) return TRUE;
    if(eq(cls,L"Static")) { style=GetWindowLongW(h,GWL_STYLE)&31; if(style!=0&&style!=1&&style!=2&&style!=11&&style!=12) return TRUE; }
    else if(!prefix(cls,L"WindowsForms10.STATIC.")) return TRUE;
    if(!readControl(h,t,COUNT(t))) {m->ok=FALSE;return FALSE;}
    n=length(t); if(!n) return TRUE;
    if(m->length+n+2>=MAX_MESSAGE) {m->ok=FALSE;return FALSE;}
    /* Preserve message boundaries and all whitespace. */
    if(m->length) m->dest[m->length++]=31;
    copy(m->dest+m->length,MAX_MESSAGE-m->length,t); m->length+=n;
    return TRUE;
}
static BOOL messageFor(HWND root,WCHAR *s) { MessageScan m; s[0]=0; m.dest=s;m.length=0;m.ok=TRUE;EnumChildWindows(root,collectMessage,(LPARAM)&m);return m.ok; }
static BOOL CALLBACK findButton(HWND h,LPARAM param) {
    ButtonScan *b=(ButtonScan*)param; WCHAR cls[256],t[512];
    if(!IsWindowVisible(h)||GetDlgCtrlID(h)!=b->rule->controlId||!readClass(h,cls,COUNT(cls))||!eq(cls,b->rule->buttonClass)||!isButton(h,cls)) return TRUE;
    if(!readControl(h,t,COUNT(t))) {b->ok=FALSE;return FALSE;}
    if(eq(t,b->rule->buttonText)) {b->button=h; if(++b->matches>1) return FALSE;}
    return TRUE;
}
static HWND uniqueButton(HWND root,const Rule *r) {ButtonScan b; b.rule=r;b.button=NULL;b.matches=0;b.ok=TRUE;EnumChildWindows(root,findButton,(LPARAM)&b);return b.ok&&b.matches==1?b.button:NULL;}
static BOOL sameDialog(const Rule *a,const Rule *b) {return eqi(a->exe,b->exe)&&eq(a->windowClass,b->windowClass)&&eq(a->title,b->title)&&eq(a->message,b->message);}
static BOOL sameRule(const Rule *a,const Rule *b) {return sameDialog(a,b)&&eq(a->buttonClass,b->buttonClass)&&eq(a->buttonText,b->buttonText)&&a->controlId==b->controlId;}
static BOOL validRule(const Rule *r) {
    return terminated(r->exe,COUNT(r->exe))&&r->exe[0]&&terminated(r->windowClass,COUNT(r->windowClass))&&r->windowClass[0]&&terminated(r->title,COUNT(r->title))&&r->title[0]&&terminated(r->buttonClass,COUNT(r->buttonClass))&&r->buttonClass[0]&&terminated(r->buttonText,COUNT(r->buttonText))&&terminated(r->message,COUNT(r->message));
}
static BOOL setupPaths(void) {
    DWORD n=GetModuleFileNameW(NULL,rulesPath,COUNT(rulesPath)); unsigned i;
    if(!n||n>=COUNT(rulesPath)-1) return FALSE;
    for(i=n;i>0;i--) if(rulesPath[i-1]==L'\\'||rulesPath[i-1]==L'/') break;
    if(!i||i+length(L"DialogAway.rules.tmp")>=COUNT(rulesPath)) return FALSE;
    rulesPath[i]=0; copy(tempPath,COUNT(tempPath),rulesPath);
    append(rulesPath,COUNT(rulesPath),L"DialogAway.rules"); append(tempPath,COUNT(tempPath),L"DialogAway.rules.tmp"); return TRUE;
}
static BOOL readExact(HANDLE f,void *buf,DWORD size) {DWORD n=0;return ReadFile(f,buf,size,&n,NULL)&&n==size;}
static BOOL writeExact(HANDLE f,const void *buf,DWORD size) {DWORD n=0;return WriteFile(f,buf,size,&n,NULL)&&n==size;}
static BOOL loadRules(void) {
    HANDLE f; Header h; DWORD size; int i;
    if(!setupPaths()) return FALSE;
    f=CreateFileW(rulesPath,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND;
    size=GetFileSize(f,NULL);
    delayMs=DEFAULT_DELAY;
    if(!readExact(f,&h,sizeof(h))||h.magic!=MAGIC||(h.version!=1&&h.version!=VERSION)||h.count>MAX_RULES||h.paused>1||size!=sizeof(h)+(h.version==VERSION?sizeof(DWORD):0)+h.count*sizeof(Rule)||(h.version==VERSION&&(!readExact(f,&delayMs,sizeof(delayMs))||delayMs>MAX_DELAY))||!readExact(f,rules,h.count*sizeof(Rule))) { CloseHandle(f);return FALSE; }
    CloseHandle(f);
    for(i=0;i<(int)h.count;i++) {int j;if(!validRule(&rules[i]))return FALSE;for(j=0;j<i;j++)if(sameDialog(&rules[i],&rules[j]))return FALSE;}
    ruleCount=(int)h.count;paused=h.paused!=0;return TRUE;
}
static BOOL saveRules(void) {
    HANDLE f;Header h;BOOL ok;
    if(!storageOK) return FALSE;
    h.magic=MAGIC;h.version=VERSION;h.count=(DWORD)ruleCount;h.paused=paused?1:0;
    f=CreateFileW(tempPath,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL); if(f==INVALID_HANDLE_VALUE) return FALSE;
    ok=writeExact(f,&h,sizeof(h))&&writeExact(f,&delayMs,sizeof(delayMs))&&writeExact(f,rules,ruleCount*sizeof(Rule))&&FlushFileBuffers(f);CloseHandle(f);
    if(ok) ok=MoveFileExW(tempPath,rulesPath,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok) DeleteFileW(tempPath);return ok;
}
static void describe(const Rule *r,WCHAR *s,unsigned cap,BOOL full) {
    unsigned i; WCHAR c[2];s[0]=0;
    append(s,cap,L"Program: ");append(s,cap,full?r->exe:baseName(r->exe));
    append(s,cap,L"\r\nWindow: ");append(s,cap,r->title);
    append(s,cap,L"\r\nButton: ");append(s,cap,r->buttonText[0]?r->buttonText:L"(no caption)");
    if(full) {append(s,cap,L"  (ID ");appendNum(s,cap,(DWORD)r->controlId);append(s,cap,L")");}
    append(s,cap,L"\r\nMessage: ");
    if(!r->message[0]) append(s,cap,L"(No readable static text. Matches only the other fields.)");
    else {c[1]=0;for(i=0;r->message[i]&&length(s)+3<cap;i++) {if(r->message[i]==31) append(s,cap,L"\r\n");else {c[0]=r->message[i];append(s,cap,c);}}}
}
static int selected(void) {return (int)SendMessageW(listBox,LB_GETCURSEL,0,0);}
static void updateDetails(void) {
    int i=selected();
    if(i>=0&&i<ruleCount) {describe(&rules[i],textBuffer,COUNT(textBuffer),TRUE);SetWindowTextW(details,textBuffer);}
    else SetWindowTextW(details,L"Select a rule to inspect its exact matching criteria.\r\n\r\nTo add a rule, open the unwanted dialog, click Pick (F8), hover over its button and press F8.");
    EnableWindow(removeButton,!picking&&storageOK&&i>=0&&i<ruleCount);
}
static BOOL parseDelay(const WCHAR *s,DWORD *value) {
    DWORD n=0;if(!*s)return FALSE;
    while(*s){if(*s<L'0'||*s>L'9')return FALSE;n=n*10+(DWORD)(*s++-L'0');if(n>MAX_DELAY)return FALSE;}
    *value=n;return TRUE;
}
static void setDelayEdit(void) {WCHAR s[16];s[0]=0;appendNum(s,COUNT(s),delayMs);if(delayEdit)SetWindowTextW(delayEdit,s);}
static void applyDelay(void) {
    WCHAR s[32];DWORD value,previous=delayMs;
    if(picking||editing||!storageOK)return;
    if(!GetWindowTextW(delayEdit,s,COUNT(s))||!parseDelay(s,&value)) {editing=TRUE;errorBox(L"Enter a delay from 0 to 600000 milliseconds.");editing=FALSE;return;}
    delayMs=value;
    if(!saveRules()){delayMs=previous;editing=TRUE;errorBox(L"Could not save the delay setting.");editing=FALSE;}
    else clearPending();
    setDelayEdit();
}
static void refreshStatus(void) {
    WCHAR s[160];
    if(picking) {setStatus(L"Hover over the target button and press F8.\r\nClick Cancel to stop picking.");return;}
    if(!storageOK) {setStatus(L"Rules file cannot be read. Monitoring disabled.");return;}
    copy(s,COUNT(s),paused?L"Paused  |  ":L"Monitoring  |  ");appendNum(s,COUNT(s),ruleCount);append(s,COUNT(s),L" rule(s)\r\n");appendNum(s,COUNT(s),clicks);append(s,COUNT(s),L" sent  |  ");appendNum(s,COUNT(s),failures);append(s,COUNT(s),L" blocked");setStatus(s);
    if(actionLabel) {const WCHAR *action=lastAction[0]?lastAction:L"No automatic click sent yet.";if(!eq(displayedAction,action)){SetWindowTextW(actionLabel,action);copy(displayedAction,COUNT(displayedAction),action);}}
}
static void refreshList(int sel) {
    int i,extent=0; WCHAR s[1024];HDC dc=GetDC(listBox);HGDIOBJ oldFont=NULL;SIZE size;
    if(dc&&guiFont)oldFont=SelectObject(dc,guiFont);
    SendMessageW(listBox,LB_RESETCONTENT,0,0);
    for(i=0;i<ruleCount;i++) {copy(s,COUNT(s),baseName(rules[i].exe));append(s,COUNT(s),L"  |  ");append(s,COUNT(s),rules[i].title);append(s,COUNT(s),L"  ->  ");append(s,COUNT(s),rules[i].buttonText[0]?rules[i].buttonText:L"(no caption)");SendMessageW(listBox,LB_ADDSTRING,0,(LPARAM)s);if(dc&&GetTextExtentPoint32W(dc,s,(int)length(s),&size)&&size.cx+8>extent)extent=size.cx+8;}
    if(dc){if(oldFont&&oldFont!=(HGDIOBJ)-1)SelectObject(dc,oldFont);ReleaseDC(listBox,dc);}
    SendMessageW(listBox,LB_SETHORIZONTALEXTENT,(WPARAM)extent,0);
    if(sel>=0&&sel<ruleCount) SendMessageW(listBox,LB_SETCURSEL,sel,0);
    SetWindowTextW(pickButton,picking?L"Cancel":L"Pick (F8)");
    SetWindowTextW(pauseButton,paused?L"Resume":L"Pause");EnableWindow(pickButton,storageOK&&(picking||ruleCount<MAX_RULES));EnableWindow(pauseButton,storageOK&&!picking);EnableWindow(delayEdit,storageOK&&!picking);EnableWindow(applyButton,storageOK&&!picking);updateDetails();refreshStatus();
}
static void finishPick(void) {clearPending();UnregisterHotKey(mainWindow,PICK_HOTKEY);picking=FALSE;refreshList(selected());}
static void startPick(void) {
    if(picking) {finishPick();return;}
    if(!storageOK||ruleCount>=MAX_RULES) return;
    if(!RegisterHotKey(mainWindow,PICK_HOTKEY,MOD_NOREPEAT,VK_F8)) {errorBox(L"F8 is already registered by another application. Close that application and try again.");return;}
    picking=TRUE;clearPending();refreshList(selected());
}
static void restore(void);
static void capture(void) {
    POINT p; HWND hover,button,root;int i;BOOL ok;DWORD pid;UiaObject *pattern=NULL;
    if(!picking) return;
    UnregisterHotKey(mainWindow,PICK_HOTKEY);
    memset(&candidate,0,sizeof(candidate));
    if(!GetCursorPos(&p)) {finishPick();return;}
    hover=button=WindowFromPoint(p);
    while(button) {if(readClass(button,candidate.buttonClass,COUNT(candidate.buttonClass))&&isButton(button,candidate.buttonClass)) break;button=GetParent(button);}
    root=button?GetAncestor(button,GA_ROOT):NULL;
    ok=button&&root&&root!=button&&root!=mainWindow&&IsWindowVisible(root)&&IsWindowVisible(button)&&processPath(root,candidate.exe,NULL)&&readTitle(root,candidate.title,COUNT(candidate.title))&&readClass(root,candidate.windowClass,COUNT(candidate.windowClass))&&readControl(button,candidate.buttonText,COUNT(candidate.buttonText))&&messageFor(root,candidate.message);
    if(ok) {candidate.controlId=GetDlgCtrlID(button);ok=uniqueButton(root,&candidate)==button;}
    if(!button&&hover) {
        root=GetAncestor(hover,GA_ROOT);
        ok=root&&root!=mainWindow&&IsWindowVisible(root)&&processPath(root,candidate.exe,&pid)&&
           readTitle(root,candidate.title,COUNT(candidate.title))&&readClass(root,candidate.windowClass,COUNT(candidate.windowClass))&&
           obsQtWindow(candidate.exe,candidate.windowClass)&&GetPhysicalCursorPos(&p)&&
           uiaFindButton(root,pid,&p,candidate.buttonText,NULL,candidate.message,&pattern);
        if(ok){copy(candidate.buttonClass,COUNT(candidate.buttonClass),UIA_RULE_CLASS);candidate.controlId=0;}
        uiaRelease(pattern);
    }
    restore();
    if(!ok) {errorBox(L"Cannot identify a unique supported button. Hover over a standard button in a titled dialog from another program, then try again. Custom controls, unreadable text or elevated windows may not be supported.");finishPick();return;}
    for(i=0;i<ruleCount;i++) if(sameDialog(&rules[i],&candidate)) {BOOL identical=sameRule(&rules[i],&candidate);finishPick();refreshList(i);MessageBoxW(mainWindow,identical?L"This rule already exists.":L"A rule for this exact dialog already exists. Remove the old rule before choosing a different button.",L"DialogAway",MB_OK|MB_ICONINFORMATION);return;}
    describe(&candidate,textBuffer,COUNT(textBuffer),TRUE);if(length(textBuffer)>1300){textBuffer[1300]=0;append(textBuffer,COUNT(textBuffer),L"... (full text in rule details)");}append(textBuffer,COUNT(textBuffer),L"\r\n\r\nAutomatically click this exact button whenever the matching dialog appears?\r\nOnly approve harmless messages. The currently open dialog may be clicked as soon as monitoring resumes.");
    if(MessageBoxW(mainWindow,textBuffer,L"Confirm automatic click",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES) {
        memcpy(&rules[ruleCount],&candidate,sizeof(Rule));++ruleCount;
        if(!saveRules()) {--ruleCount;errorBox(L"Cannot save DialogAway.rules. Put DialogAway.exe in a writable folder and try again.");}
        else {finishPick();refreshList(ruleCount-1);return;}
    }
    finishPick();
}
static void removeRule(void) {
    int i=selected(),j;
    if(picking||editing||i<0||i>=ruleCount) return;
    editing=TRUE;clearPending();
    if(MessageBoxW(mainWindow,L"Remove the selected automatic click rule?",L"DialogAway",MB_YESNO|MB_DEFBUTTON2)==IDYES) {
        memcpy(&backup,&rules[i],sizeof(Rule));for(j=i;j<ruleCount-1;j++) memcpy(&rules[j],&rules[j+1],sizeof(Rule));--ruleCount;
        if(!saveRules()) {for(j=ruleCount;j>i;j--) memcpy(&rules[j],&rules[j-1],sizeof(Rule));memcpy(&rules[i],&backup,sizeof(Rule));++ruleCount;errorBox(L"Cannot save the rules file. Rule was not removed.");}
        refreshList(i<ruleCount?i:ruleCount-1);
    }
    editing=FALSE;
}
static void togglePause(void) {
    if(picking||!storageOK) return;paused=!paused;clearPending();
    if(!saveRules()) errorBox(L"Monitoring state changed for this session, but could not be saved to disk.");
    refreshList(selected());
}
static BOOL seenBefore(HWND root,DWORD pid) {int i;for(i=0;i<newCount;i++) if(newSeen[i].dialog==root&&newSeen[i].pid==pid) return TRUE;return FALSE;}
static BOOL CALLBACK scanWindow(HWND root,LPARAM unused) {
    WCHAR title[512],cls[256];DWORD pid=0,pidCheck=0;int i,id;BOOL haveProcess=FALSE,haveMessage=FALSE,sent; HWND button;const Rule *r;UiaObject *pattern;
    (void)unused;
    if(root==mainWindow||!IsWindowVisible(root)||IsIconic(root)||!IsWindowEnabled(root)||!readTitle(root,title,COUNT(title))||!readClass(root,cls,COUNT(cls))) return TRUE;
    for(i=0;i<ruleCount;i++) {
        r=&rules[i];if(!eq(title,r->title)||!eq(cls,r->windowClass)) continue;
        if(!haveProcess) {if(!processPath(root,processBuffer,&pid)) return TRUE;haveProcess=TRUE;if(seenBefore(root,pid))return TRUE;}
        if(!eqi(processBuffer,r->exe)) continue;
        pattern=NULL;
        if(uiaRule(r)) {
            haveMessage=FALSE;
            if(!obsQtWindow(r->exe,cls)||!uiaFindButton(root,pid,NULL,NULL,r->buttonText,messageBuffer,&pattern))continue;
            if(!eq(messageBuffer,r->message)){uiaRelease(pattern);continue;}
            /* Qt widgets have no individual HWND; the rule and root identify the pending click. */
            button=root;
        } else {
            if(!haveMessage) {if(!messageFor(root,messageBuffer)) return TRUE;haveMessage=TRUE;}
            if(!eq(messageBuffer,r->message)) continue;
            button=uniqueButton(root,r);if(!button||!IsWindowEnabled(button)) continue;
        }
        /* Check that the selected HWND is still a child of the same process/root. */
        GetWindowThreadProcessId(button,&pidCheck);
        if(pidCheck!=pid||GetAncestor(button,GA_ROOT)!=root||!IsWindowVisible(button)||!IsWindow(root)||!IsWindowEnabled(root)) {uiaRelease(pattern);continue;}
        if(newCount>=MAX_SEEN) {uiaRelease(pattern);return FALSE;}
        {
            int j; Seen *pending=&newSeen[newCount++];
            pending->dialog=root;pending->button=button;pending->pid=pid;pending->rule=i;pending->since=scanTick;pending->done=FALSE;
            for(j=0;j<oldCount;j++) if(!oldSeen[j].done&&oldSeen[j].dialog==root&&oldSeen[j].pid==pid&&oldSeen[j].button==button&&oldSeen[j].rule==i){pending->since=oldSeen[j].since;break;}
            if((DWORD)(scanTick-pending->since)<delayMs){uiaRelease(pattern);return TRUE;}
            pending->done=TRUE;
        }
        {
            id=GetDlgCtrlID(button);
            /* Standard dialogs use BN_CLICKED/WM_COMMAND; no focus change is needed. */
            if(pattern){sent=uiaInvoke(pattern);uiaRelease(pattern);}
            else if(eq(cls,L"#32770")&&eq(r->buttonClass,L"Button")&&GetParent(button)==root&&id>0&&id<=65535) sent=PostMessageW(root,WM_COMMAND,MAKEWPARAM(id,0),(LPARAM)button);
            else sent=PostMessageW(button,BM_CLICK,0,0);
            if(sent) {++clicks;copy(lastAction,COUNT(lastAction),L"Last click sent: ");}
            else {++failures;copy(lastAction,COUNT(lastAction),L"Click blocked: ");}
            append(lastAction,COUNT(lastAction),baseName(r->exe));append(lastAction,COUNT(lastAction),L" / ");append(lastAction,COUNT(lastAction),r->title);
            /* On failure, suppress repeated attempts until this window disappears. */
        }
        /* Never dispatch two actions to the same dialog in a single scan. */
        return TRUE;
    }
    return TRUE;
}
static void scan(void) {
    int i; DWORD pid;
    if(scanning) return;
    scanning=TRUE;newCount=0;scanTick=GetTickCount();
    /* Preserve prior attempts until the whole dialog is hidden/destroyed, even
       if its button or message temporarily changes or becomes disabled. */
    for(i=0;i<oldCount;i++) {pid=0;if(oldSeen[i].done&&IsWindow(oldSeen[i].dialog)&&IsWindowVisible(oldSeen[i].dialog)) {GetWindowThreadProcessId(oldSeen[i].dialog,&pid);if(pid==oldSeen[i].pid)newSeen[newCount++]=oldSeen[i];}}
    if(!paused&&!picking&&!editing&&storageOK&&ruleCount) EnumWindows(scanWindow,0);
    memcpy(oldSeen,newSeen,newCount*sizeof(Seen));oldCount=newCount;scanning=FALSE;refreshStatus();
}
#ifdef DIALOGAWAY_MINI_WINAPI
static NOTIFYICONDATA_V1W tray;
#else
static NOTIFYICONDATAW tray;
#endif
static BOOL addTray(void) {
    memset(&tray,0,sizeof(tray));
#ifdef DIALOGAWAY_MINI_WINAPI
    tray.cbSize=sizeof(tray);
#else
    tray.cbSize=NOTIFYICONDATAW_V1_SIZE;
#endif
    tray.hWnd=mainWindow;tray.uID=1;tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;tray.uCallbackMessage=WM_TRAY;tray.hIcon=smallIcon;copy(tray.szTip,64,L"DialogAway - automatic dialog closer");trayAdded=Shell_NotifyIconW(NIM_ADD,&tray);return trayAdded;
}
static void restore(void) {refreshAutostart();ShowWindow(mainWindow,SW_RESTORE);ShowWindow(mainWindow,SW_SHOW);SetForegroundWindow(mainWindow);}
static void hideToTray(void) {if(picking) finishPick();if(trayAdded||addTray()) ShowWindow(mainWindow,SW_HIDE);else restore();}
static void trayMenu(void) {POINT p;HMENU m=CreatePopupMenu();UINT cmd;if(!m)return;AppendMenuW(m,MF_STRING,ID_SHOW,L"Open DialogAway");AppendMenuW(m,MF_STRING,ID_PAUSE,paused?L"Resume monitoring":L"Pause monitoring");AppendMenuW(m,MF_SEPARATOR,0,NULL);AppendMenuW(m,MF_STRING,ID_EXIT,L"Exit");GetCursorPos(&p);SetForegroundWindow(mainWindow);cmd=(UINT)TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,mainWindow,NULL);DestroyMenu(m);PostMessageW(mainWindow,WM_NULL,0,0);if(cmd) PostMessageW(mainWindow,WM_COMMAND,cmd,0);}
static HWND child(const WCHAR *cls,const WCHAR *label,DWORD ex,DWORD style,int x,int y,int w,int h,int id) {
    HWND c=CreateWindowExW(ex,cls,label,WS_CHILD|WS_VISIBLE|style,x,y,w,h,mainWindow,(HMENU)(ULONG_PTR)id,instance,NULL);if(c)SendMessageW(c,WM_SETFONT,(WPARAM)(guiFont?guiFont:GetStockObject(DEFAULT_GUI_FONT)),TRUE);return c;
}
/* Only the optional details area changes size. The compact window keeps all
   everyday controls visible and preserves the exact rule matching logic. */
static BOOL frameSize(int height,RECT *r) {
    r->left=0;r->top=0;r->right=CLIENT_W;r->bottom=height;
    return AdjustWindowRectEx(r,MAIN_STYLE,FALSE,0);
}
static void toggleDetails(void) {
    RECT r;BOOL open=!expanded;
    if(!frameSize(open?EXPANDED_H:COMPACT_H,&r))return;
    if(!SetWindowPos(mainWindow,NULL,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))return;
    expanded=open;
    ShowWindow(detailsLabel,open?SW_SHOW:SW_HIDE);
    ShowWindow(details,open?SW_SHOW:SW_HIDE);
    ShowWindow(actionLabel,open?SW_SHOW:SW_HIDE);
    SetWindowTextW(detailsButton,open?L"Less":L"Details");
    if(open)updateDetails();
}
static LRESULT CALLBACK wndProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if(taskbarCreated&&msg==taskbarCreated) {trayAdded=FALSE;addTray();if(!trayAdded)restore();return 0;}
    if(showMessage&&msg==showMessage){restore();return 0;}
    switch(msg) {
    case WM_CTLCOLORSTATIC: {
        int bg=(HWND)l==details?COLOR_WINDOW:COLOR_BTNFACE;
        SetBkColor((HDC)w,GetSysColor(bg));SetTextColor((HDC)w,GetSysColor((HWND)l==details?COLOR_WINDOWTEXT:COLOR_BTNTEXT));return (LRESULT)GetSysColorBrush(bg);
    }
    case WM_CREATE:
        mainWindow=h;
        pickButton=child(L"BUTTON",L"Pick (F8)",0,WS_TABSTOP|BS_PUSHBUTTON,8,8,96,24,ID_PICK);
        removeButton=child(L"BUTTON",L"Remove",0,WS_TABSTOP|BS_PUSHBUTTON,108,8,68,24,ID_REMOVE);
        pauseButton=child(L"BUTTON",L"Pause",0,WS_TABSTOP|BS_PUSHBUTTON,180,8,62,24,ID_PAUSE);
        detailsButton=child(L"BUTTON",L"Details",0,WS_TABSTOP|BS_PUSHBUTTON,246,8,74,24,ID_DETAILS);
        child(L"STATIC",L"Delay (ms):",0,SS_NOPREFIX,8,43,65,17,0);
        delayEdit=child(L"EDIT",L"",WS_EX_CLIENTEDGE,WS_TABSTOP|ES_NUMBER|ES_AUTOHSCROLL,77,38,72,23,ID_DELAY);
        SendMessageW(delayEdit,EM_SETLIMITTEXT,6,0);
        applyButton=child(L"BUTTON",L"Apply",0,WS_TABSTOP|BS_PUSHBUTTON,154,37,54,24,ID_APPLY);
        child(L"STATIC",L"0 = immediate",0,SS_NOPREFIX,216,43,104,17,0);
        child(L"STATIC",L"Saved rules",0,SS_NOPREFIX,8,63,116,17,0);
        autostartCheck=child(L"BUTTON",L"Autostart with Windows",0,WS_TABSTOP|BS_AUTOCHECKBOX,130,62,190,18,ID_AUTOSTART);
        listBox=child(L"LISTBOX",L"",WS_EX_CLIENTEDGE,WS_TABSTOP|WS_VSCROLL|WS_HSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,8,80,312,68,ID_LIST);
        statusLabel=child(L"STATIC",L"",0,SS_NOPREFIX,8,152,312,32,0);
        detailsLabel=child(L"STATIC",L"Selected rule details",0,SS_NOPREFIX,8,191,312,18,0);
        details=child(L"EDIT",L"",WS_EX_CLIENTEDGE,ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,8,211,312,100,0);
        actionLabel=child(L"STATIC",L"",0,SS_NOPREFIX,8,315,312,32,0);
        if(!pickButton||!removeButton||!pauseButton||!detailsButton||!listBox||!details||!detailsLabel||!actionLabel||!statusLabel||!delayEdit||!applyButton||!autostartCheck)return -1;
        ShowWindow(detailsLabel,SW_HIDE);ShowWindow(details,SW_HIDE);ShowWindow(actionLabel,SW_HIDE);
        setDelayEdit();refreshAutostart();refreshList(ruleCount?0:-1);return 0;
    case WM_COMMAND:
        switch(LOWORD(w)) {case ID_PICK:startPick();break;case ID_REMOVE:removeRule();break;case ID_PAUSE:togglePause();break;case ID_DETAILS:toggleDetails();break;case ID_LIST:if(HIWORD(w)==LBN_SELCHANGE)updateDetails();break;case ID_SHOW:restore();break;case ID_EXIT:DestroyWindow(h);break;case ID_APPLY:applyDelay();break;case ID_AUTOSTART:if(HIWORD(w)==BN_CLICKED)applyAutostart();break;}
        return 0;
    case WM_HOTKEY:if(w==PICK_HOTKEY)capture();return 0;
    case WM_TIMER:if(w==TIMER_SCAN)scan();return 0;
    case WM_SIZE:if(w==SIZE_MINIMIZED)hideToTray();return 0;
    case WM_TRAY:if(l==WM_LBUTTONUP||l==WM_LBUTTONDBLCLK)restore();else if(l==WM_RBUTTONUP)trayMenu();return 0;
    case WM_CLOSE:hideToTray();return 0;
    case WM_DESTROY:KillTimer(h,TIMER_SCAN);UnregisterHotKey(h,PICK_HOTKEY);if(trayAdded)Shell_NotifyIconW(NIM_DELETE,&tray);if(guiFont)DeleteObject(guiFont);PostQuitMessage(0);return 0;
    default:return DefWindowProcW(h,msg,w,l);
    }
}
static BOOL argumentIs(const WCHAR *argument) {
    const WCHAR *p=GetCommandLineW();
    if(*p==L'"'){++p;while(*p&&*p!=L'"')++p;if(*p)++p;}else while(*p&&*p!=L' '&&*p!=L'\t')++p;
    while(*p==L' '||*p==L'\t')++p;
    return eq(p,argument);
}
static int run(void) {
    WNDCLASSEXW wc;MSG m;HWND h;BOOL result;RECT frame;
    showMessage=RegisterWindowMessageW(L"DialogAway.Show.Main.1");
    mutexHandle=CreateMutexW(NULL,FALSE,L"Local\\DialogAway.Portable.1");
    if(!mutexHandle||GetLastError()==ERROR_ALREADY_EXISTS) {HWND existing=FindWindowW(L"DialogAway.Main.1",NULL);if(existing){if(showMessage&&!argumentIs(L"--tray"))PostMessageW(existing,showMessage,0,0);}else if(!argumentIs(L"--tray"))MessageBoxW(NULL,L"DialogAway is already running, or could not start a single instance. Check the system tray.",L"DialogAway",MB_OK|MB_ICONINFORMATION);if(mutexHandle)CloseHandle(mutexHandle);return 1;}
    storageOK=loadRules();if(!storageOK) {ruleCount=0;paused=TRUE;}
    instance=GetModuleHandleW(NULL);appIcon=LoadIconW(instance,(LPCWSTR)ICON_ID);if(!appIcon)appIcon=LoadIconW(NULL,IDI_APPLICATION);
    smallIcon=(HICON)LoadImageW(instance,(LPCWSTR)ICON_ID,IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);if(!smallIcon)smallIcon=appIcon;
    guiFont=CreateFontW(-12,0,0,0,400,0,0,0,1,0,0,0,0,L"Segoe UI");taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    memset(&wc,0,sizeof(wc));wc.cbSize=sizeof(wc);wc.lpfnWndProc=wndProc;wc.hInstance=instance;wc.hIcon=appIcon;wc.hIconSm=smallIcon;wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(ULONG_PTR)(COLOR_BTNFACE+1);wc.lpszClassName=L"DialogAway.Main.1";
    if(!RegisterClassExW(&wc))return 2;
    if(!frameSize(COMPACT_H,&frame))return 3;
    h=CreateWindowExW(0,wc.lpszClassName,L"DialogAway 1.4",MAIN_STYLE,CW_USEDEFAULT,CW_USEDEFAULT,frame.right-frame.left,frame.bottom-frame.top,NULL,NULL,instance,NULL);if(!h)return 3;
    if(!addTray()||!storageOK||argumentIs(L"--show")) {ShowWindow(h,SW_SHOW);UpdateWindow(h);}
    if(!storageOK)errorBox(L"DialogAway.rules cannot be read or is invalid. No clicks will be sent. Move the rules file to a safe location or use a writable folder, then restart.");
    if(!SetTimer(h,TIMER_SCAN,CLICK_INTERVAL,NULL)) {restore();paused=TRUE;refreshList(selected());errorBox(L"Could not start the monitoring timer. Restart DialogAway to try again.");}
    while((result=GetMessageW(&m,NULL,0,0))>0){
        if(m.message==WM_KEYDOWN&&m.wParam==VK_F4&&(GetKeyState(VK_CONTROL)&0x8000)){hideToTray();continue;}
        TranslateMessage(&m);DispatchMessageW(&m);
    }
    uiaClose();CloseHandle(mutexHandle);return result<0?4:(int)m.wParam;
}
#if defined(DIALOGAWAY_HOST_TEST)
/* Test harness supplies main. */
#elif defined(DIALOGAWAY_MINI_WINAPI)
void WINAPI start(void) {ExitProcess((UINT)run());}
#else
int WINAPI wWinMain(HINSTANCE h,HINSTANCE prev,LPWSTR cmd,int show) {(void)h;(void)prev;(void)cmd;(void)show;return run();}
#endif
