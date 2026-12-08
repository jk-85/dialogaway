/* Host-side regression tests: simulate HWNDs and Win32 messages, not the Windows GUI. */
#define DIALOGAWAY_MINI_WINAPI
#define DIALOGAWAY_HOST_TEST
#include "DialogAway.c"
#include <assert.h>
#include <stdio.h>
typedef struct Fake { const WCHAR *cls,*text,*path; int id,style; DWORD pid; BOOL visible,enabled,exists; struct Fake *parent; } Fake;
static Fake dialog={L"#32770",L"Notice",L"C:\\Demo.exe",0,0,123,1,1,1,NULL};
static Fake label={L"Static",L"A harmless reminder.",NULL,100,0,123,1,1,1,&dialog};
static Fake button={L"Button",L"OK",NULL,1,0,123,1,1,1,&dialog};
static Fake duplicate={L"Button",L"OK",NULL,1,0,123,0,1,1,&dialog};
static DWORD now;
DWORD GetTickCount(void){return now;}
static int posted,blocked,allowPost=1;static HWND lastTarget;static UINT lastMsg;static WPARAM lastW;static LPARAM lastL;
static Fake *all[]={&label,&button,&duplicate};
int CompareStringOrdinal(LPCWSTR a,int an,LPCWSTR b,int bn,BOOL ignore){(void)an;(void)bn;while(*a&&*b){WCHAR x=*a++,y=*b++;if(ignore){if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;}if(x!=y)return x<y?1:3;}return *a==*b?2:*a?3:1;}
BOOL IsWindowVisible(HWND h){return ((Fake*)h)->visible;}
BOOL IsWindow(HWND h){return ((Fake*)h)->exists;}
BOOL IsWindowEnabled(HWND h){return ((Fake*)h)->enabled;}
BOOL IsIconic(HWND h){(void)h;return FALSE;}
int GetClassNameW(HWND h,LPWSTR s,int cap){copy(s,cap,((Fake*)h)->cls);return length(s);}
int GetWindowTextW(HWND h,LPWSTR s,int cap){copy(s,cap,((Fake*)h)->text);return length(s);}
int GetDlgCtrlID(HWND h){return ((Fake*)h)->id;}
LONG GetWindowLongW(HWND h,int index){(void)index;return ((Fake*)h)->style;}
DWORD GetWindowThreadProcessId(HWND h,DWORD *p){*p=((Fake*)h)->pid;return 1;}
DWORD GetCurrentProcessId(void){return 999;}
HANDLE OpenProcess(DWORD flags,BOOL inherit,DWORD pid){(void)flags;(void)inherit;return pid==dialog.pid?&dialog:NULL;}
BOOL QueryFullProcessImageNameW(HANDLE p,DWORD flags,LPWSTR s,DWORD *n){(void)flags;copy(s,*n,((Fake*)p)->path);*n=length(s);return TRUE;}
BOOL CloseHandle(HANDLE h){(void)h;return TRUE;}
LRESULT SendMessageTimeoutW(HWND h,UINT m,WPARAM w,LPARAM l,UINT flags,UINT t,DWORD_PTR *n){(void)m;(void)flags;(void)t;copy((WCHAR*)l,w,((Fake*)h)->text);*n=length((WCHAR*)l);return 1;}
BOOL EnumChildWindows(HWND h,WNDENUMPROC cb,LPARAM l){unsigned i;for(i=0;i<COUNT(all);i++)if(all[i]->exists&&all[i]->parent==h&&!cb(all[i],l))return FALSE;return TRUE;}
BOOL EnumWindows(WNDENUMPROC cb,LPARAM l){return dialog.exists?cb(&dialog,l):TRUE;}
HWND GetParent(HWND h){return ((Fake*)h)->parent;}
HWND GetAncestor(HWND h,UINT f){(void)f;while(((Fake*)h)->parent)h=((Fake*)h)->parent;return h;}
BOOL PostMessageW(HWND h,UINT m,WPARAM w,LPARAM l){if(!allowPost){blocked++;return FALSE;}posted++;lastTarget=h;lastMsg=m;lastW=w;lastL=l;return TRUE;}
BOOL SetWindowTextW(HWND h,LPCWSTR s){(void)h;(void)s;return TRUE;}
/* File API mocks: exercise the exact v1 and v2 binary configuration formats. */
static unsigned char disk[sizeof(Header)+sizeof(DWORD)+2*sizeof(Rule)], temporary[sizeof(disk)];
static DWORD diskSize, tempSize, readOffset, mockError;
static int diskExists=0, readHandle, writeHandle;
static const WCHAR *modulePath=L"C:\\Test Folder\\DialogAway.exe";
DWORD GetModuleFileNameW(HINSTANCE h,LPWSTR s,DWORD n){(void)h;if(length(modulePath)>=n)return n;copy(s,n,modulePath);return length(s);}
DWORD GetLastError(void){return mockError;}
HANDLE CreateFileW(LPCWSTR path,DWORD access,DWORD share,LPVOID sa,DWORD disposition,DWORD flags,HANDLE templateFile){(void)path;(void)share;(void)sa;(void)disposition;(void)flags;(void)templateFile;if(access==GENERIC_READ){if(!diskExists){mockError=ERROR_FILE_NOT_FOUND;return INVALID_HANDLE_VALUE;}readOffset=0;return &readHandle;}tempSize=0;return &writeHandle;}
DWORD GetFileSize(HANDLE h,DWORD *high){(void)h;(void)high;return diskSize;}
BOOL ReadFile(HANDLE h,LPVOID buf,DWORD size,DWORD *n,LPVOID overlapped){(void)overlapped;assert(h==&readHandle);if(size>diskSize-readOffset)size=diskSize-readOffset;memcpy(buf,disk+readOffset,size);readOffset+=size;*n=size;return TRUE;}
BOOL WriteFile(HANDLE h,LPCVOID buf,DWORD size,DWORD *n,LPVOID overlapped){(void)overlapped;assert(h==&writeHandle);if(size>sizeof(temporary)-tempSize)return FALSE;memcpy(temporary+tempSize,buf,size);tempSize+=size;*n=size;return TRUE;}
BOOL FlushFileBuffers(HANDLE h){assert(h==&writeHandle);return TRUE;}
BOOL MoveFileExW(LPCWSTR a,LPCWSTR b,DWORD flags){(void)a;(void)b;(void)flags;memcpy(disk,temporary,tempSize);diskSize=tempSize;diskExists=1;return TRUE;}
BOOL DeleteFileW(LPCWSTR p){(void)p;return TRUE;}
static void testStorage(void){
    Header h={MAGIC,1,1,1};Rule original=rules[0];DWORD bad=MAX_DELAY+1;
    assert(sizeof(Header)==16&&sizeof(Rule)==11788&&sizeof(DWORD)==4);
    memcpy(disk,&h,sizeof(h));memcpy(disk+sizeof(h),&original,sizeof(original));diskSize=sizeof(h)+sizeof(original);diskExists=1;
    ruleCount=0;delayMs=9999;paused=FALSE;assert(loadRules());assert(ruleCount==1&&delayMs==DEFAULT_DELAY&&paused&&sameRule(&original,&rules[0]));
    delayMs=1500;paused=FALSE;assert(saveRules());memcpy(&h,disk,sizeof(h));assert(h.version==VERSION&&diskSize==sizeof(h)+sizeof(DWORD)+sizeof(Rule));
    ruleCount=0;delayMs=0;paused=TRUE;assert(loadRules());assert(ruleCount==1&&delayMs==1500&&!paused&&sameRule(&original,&rules[0]));
    memcpy(disk+sizeof(h),&bad,sizeof(bad));assert(!loadRules());
    puts("PASS: v1 rule migration, v2 saved delay and rule roundtrip, rejection of out-of-range stored delay.");
}
/* Registry mocks exercise the exact user startup value without touching a real registry. */
static int keyHandle, keyExists, valueExists, denied, denyWrites;
static DWORD valueType, valueSize;
static WCHAR regData[MAX_PATH+16];
static void checkKey(HKEY k,LPCWSTR path){assert(k==HKEY_CURRENT_USER&&eq(path,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"));}
LONG RegOpenKeyExW(HKEY k,LPCWSTR path,DWORD opt,DWORD access,HKEY *out){checkKey(k,path);assert(opt==0);if(denied||(denyWrites&&(access&KEY_SET_VALUE)))return ERROR_ACCESS_DENIED;if(!keyExists)return ERROR_FILE_NOT_FOUND;*out=&keyHandle;return ERROR_SUCCESS;}
LONG RegCreateKeyExW(HKEY k,LPCWSTR path,DWORD reserved,LPWSTR cls,DWORD opt,DWORD access,LPVOID sec,HKEY *out,DWORD *disp){checkKey(k,path);assert(reserved==0&&!cls&&opt==REG_OPTION_NON_VOLATILE&&access==KEY_SET_VALUE&&!sec&&!disp);if(denied||denyWrites)return ERROR_ACCESS_DENIED;keyExists=1;*out=&keyHandle;return ERROR_SUCCESS;}
LONG RegQueryValueExW(HKEY k,LPCWSTR name,DWORD *reserved,DWORD *type,unsigned char *data,DWORD *size){assert(k==&keyHandle&&eq(name,L"DialogAway")&&!reserved);if(denied)return ERROR_ACCESS_DENIED;if(!valueExists)return ERROR_FILE_NOT_FOUND;if(*size<valueSize){*size=valueSize;return ERROR_MORE_DATA;}*type=valueType;*size=valueSize;memcpy(data,regData,valueSize);return ERROR_SUCCESS;}
LONG RegSetValueExW(HKEY k,LPCWSTR name,DWORD reserved,DWORD type,const unsigned char *data,DWORD size){assert(k==&keyHandle&&eq(name,L"DialogAway")&&reserved==0&&type==REG_SZ&&size<=sizeof(regData));if(denied||denyWrites)return ERROR_ACCESS_DENIED;memcpy(regData,data,size);valueSize=size;valueType=type;valueExists=1;return ERROR_SUCCESS;}
LONG RegDeleteValueW(HKEY k,LPCWSTR name){assert(k==&keyHandle&&eq(name,L"DialogAway"));if(denied||denyWrites)return ERROR_ACCESS_DENIED;if(!valueExists)return ERROR_FILE_NOT_FOUND;valueExists=0;return ERROR_SUCCESS;}
LONG RegCloseKey(HKEY k){assert(k==&keyHandle);return ERROR_SUCCESS;}
static void testAutostart(void){
    WCHAR cmd[MAX_PATH+16], longPath[MAX_PATH+16];unsigned i;
    assert(startupCommand(cmd,COUNT(cmd))&&eq(cmd,L"\"C:\\Test Folder\\DialogAway.exe\" --tray"));
    assert(getAutostart()==STARTUP_OFF&&setAutostart(FALSE));
    assert(setAutostart(TRUE)&&getAutostart()==STARTUP_ON&&eq(regData,cmd));
    assert(valueSize==(length(cmd)+1)*sizeof(WCHAR)&&valueType==REG_SZ);
    denyWrites=1;assert(!setAutostart(FALSE)&&getAutostart()==STARTUP_ON);denyWrites=0;
    denied=1;assert(getAutostart()==STARTUP_UNKNOWN&&!setAutostart(FALSE)&&!setAutostart(TRUE));denied=0;
    modulePath=L"D:\\Other Folder\\DialogAway.exe";assert(getAutostart()==STARTUP_OFF&&setAutostart(FALSE)&&valueExists&&eq(regData,cmd));
    assert(setAutostart(TRUE)&&getAutostart()==STARTUP_ON&&eq(regData,L"\"D:\\Other Folder\\DialogAway.exe\" --tray"));
    assert(setAutostart(FALSE)&&getAutostart()==STARTUP_OFF&&!valueExists&&keyExists);
    assert(setAutostart(FALSE));
    assert(setAutostart(TRUE));valueType=4;assert(getAutostart()==STARTUP_OFF);valueType=REG_SZ;regData[valueSize/sizeof(WCHAR)-1]=L'x';assert(getAutostart()==STARTUP_OFF);
    for(i=0;i<255;i++)longPath[i]=L'a';longPath[i]=0;modulePath=longPath;assert(!startupCommand(cmd,COUNT(cmd))&&!setAutostart(TRUE)&&getAutostart()==STARTUP_UNKNOWN);
    modulePath=L"C:\\Test Folder\\DialogAway.exe";
    puts("PASS: opt-in startup, quoted path, registry persistence/readback, other-installation ownership, access failures, malformed values, length limit.");
}
/* UI Automation mocks: exercise the Qt path through the same COM calls as the build. */
typedef struct { const UiaSlot *vt; int refs,type,pid; BOOL enabled,offscreen; const WCHAR *name; } FakeUia;
static UiaSlot automationVt[22],elementVt[39],arrayVt[5],patternVt[4],conditionVt[3];
static FakeUia automation={automationVt,0,0,0,0,0,NULL}, uiRoot={elementVt,0,0,123,1,0,L"Notice"},
    uiLabel={elementVt,0,UIA_TEXT,123,1,0,L"A harmless reminder."},
    uiButton={elementVt,0,UIA_BUTTON,123,1,0,L"OK"},
    uiDuplicate={elementVt,0,UIA_BUTTON,123,1,1,L"OK"},
    uiArray={arrayVt,0,0,0,0,0,NULL}, uiPattern={patternVt,0,0,0,0,0,NULL}, uiCondition={conditionVt,0,0,0,0,0,NULL};
static FakeUia *uiChildren[]={&uiLabel,&uiButton,&uiDuplicate}, *uiHit=&uiButton;
static int invoked,uiAvailable=1,uiCanInvoke=1,uiInvokeOK=1,comCount;
static LONG uiRef(FakeUia *o,UiaObject **out){o->refs++;*out=(UiaObject*)o;return 0;}
static unsigned long uiReleaseMock(UiaObject *o){FakeUia *f=(FakeUia*)o;assert(f->refs>0);return --f->refs;}
LONG CoInitializeEx(LPVOID p,DWORD flags){assert(!p&&flags==0);comCount++;return 0;}
void CoUninitialize(void){assert(comCount>0);comCount--;}
LONG CoCreateInstance(const GUID *cls,LPVOID outer,DWORD ctx,const GUID *iid,void **out){assert(!outer&&ctx==1&&!memcmp(cls,&uiaClass,sizeof(GUID))&&!memcmp(iid,&uiaInterface,sizeof(GUID)));if(!uiAvailable){*out=NULL;return -1;}return uiRef(&automation,(UiaObject**)out);}
UINT SysStringLen(WCHAR *s){return s?length(s):0;}
void SysFreeString(WCHAR *s){(void)s;}
static LONG uiFromHandle(UiaObject *o,HWND h,UiaObject **out){assert(o==(UiaObject*)&automation&&h==&dialog);return uiRef(&uiRoot,out);}
static LONG uiFromPoint(UiaObject *o,POINT p,UiaObject **out){assert(o==(UiaObject*)&automation);(void)p;return uiRef(uiHit,out);}
static LONG uiCompare(UiaObject *o,UiaObject *a,UiaObject *b,BOOL *same){assert(o==(UiaObject*)&automation);*same=a==b;return 0;}
static LONG uiTrue(UiaObject *o,UiaObject **out){assert(o==(UiaObject*)&automation);return uiRef(&uiCondition,out);}
static LONG uiFind(UiaObject *o,int scope,UiaObject *cond,UiaObject **out){assert(o==(UiaObject*)&uiRoot&&scope==UIA_DESCENDANTS&&cond==(UiaObject*)&uiCondition);return uiRef(&uiArray,out);}
static LONG uiLength(UiaObject *o,int *n){assert(o==(UiaObject*)&uiArray);*n=COUNT(uiChildren);return 0;}
static LONG uiGet(UiaObject *o,int i,UiaObject **out){assert(o==(UiaObject*)&uiArray&&i>=0&&i<(int)COUNT(uiChildren));return uiRef(uiChildren[i],out);}
static LONG uiProcess(UiaObject *o,int *p){*p=((FakeUia*)o)->pid;return 0;}
static LONG uiType(UiaObject *o,int *p){*p=((FakeUia*)o)->type;return 0;}
static LONG uiNameMock(UiaObject *o,WCHAR **p){*p=(WCHAR*)((FakeUia*)o)->name;return 0;}
static LONG uiEnabled(UiaObject *o,BOOL *p){*p=((FakeUia*)o)->enabled;return 0;}
static LONG uiOffscreen(UiaObject *o,BOOL *p){*p=((FakeUia*)o)->offscreen;return 0;}
static LONG uiGetPattern(UiaObject *o,int id,const GUID *iid,void **out){assert(o==(UiaObject*)&uiButton&&id==UIA_INVOKE&&!memcmp(iid,&uiaInvokeInterface,sizeof(GUID)));if(!uiCanInvoke){*out=NULL;return -1;}return uiRef(&uiPattern,(UiaObject**)out);}
static LONG uiInvokeMock(UiaObject *o){assert(o==(UiaObject*)&uiPattern);invoked++;return uiInvokeOK?0:-1;}
#define SLOT(v,i,f) (v)[i]=(UiaSlot)(f)
static void testQt(void){
    Rule *r=&rules[0];UiaObject *pattern=NULL;POINT point={0,0};WCHAR name[512],message[MAX_MESSAGE];int nativePosted=posted;DWORD initialClicks=clicks,initialFailures=failures;
    SLOT(automationVt,2,uiReleaseMock);SLOT(automationVt,3,uiCompare);SLOT(automationVt,6,uiFromHandle);SLOT(automationVt,7,uiFromPoint);SLOT(automationVt,21,uiTrue);
    SLOT(elementVt,2,uiReleaseMock);SLOT(elementVt,6,uiFind);SLOT(elementVt,14,uiGetPattern);SLOT(elementVt,20,uiProcess);SLOT(elementVt,21,uiType);SLOT(elementVt,23,uiNameMock);SLOT(elementVt,28,uiEnabled);SLOT(elementVt,38,uiOffscreen);
    SLOT(arrayVt,2,uiReleaseMock);SLOT(arrayVt,3,uiLength);SLOT(arrayVt,4,uiGet);SLOT(patternVt,2,uiReleaseMock);SLOT(patternVt,3,uiInvokeMock);SLOT(conditionVt,2,uiReleaseMock);
    assert(obsQtWindow(L"C:\\OBS\\obs64.exe",L"Qt5152QWindowIcon")&&obsQtWindow(L"obs32.exe",L"Qt5QWindowIcon"));
    assert(!obsQtWindow(L"other.exe",L"Qt5QWindowIcon")&&!obsQtWindow(L"obs64.exe",L"#32770"));
    uiAvailable=0;assert(!uiaFindButton(&dialog,123,&point,name,NULL,message,&pattern));uiAvailable=1;
    assert(uiaFindButton(&dialog,123,&point,name,NULL,message,&pattern)&&eq(name,L"OK")&&eq(message,uiLabel.name));uiaRelease(pattern);
    uiHit=&uiLabel;assert(!uiaFindButton(&dialog,123,&point,name,NULL,message,&pattern));uiHit=&uiButton;
    uiDuplicate.offscreen=0;assert(!uiaFindButton(&dialog,123,&point,name,NULL,message,&pattern));uiDuplicate.offscreen=1;
    uiButton.pid=321;assert(!uiaFindButton(&dialog,123,&point,name,NULL,message,&pattern));uiButton.pid=123;
    uiCanInvoke=0;assert(!uiaFindButton(&dialog,123,&point,name,NULL,message,&pattern));uiCanInvoke=1;
    dialog.visible=0;scan();dialog.visible=1;dialog.path=L"C:\\OBS\\obs64.exe";dialog.cls=L"Qt5152QWindowIcon";
    copy(r->exe,COUNT(r->exe),dialog.path);copy(r->windowClass,COUNT(r->windowClass),dialog.cls);copy(r->buttonClass,COUNT(r->buttonClass),UIA_RULE_CLASS);copy(r->buttonText,COUNT(r->buttonText),L"OK");copy(r->message,COUNT(r->message),uiLabel.name);r->controlId=0;
    ruleCount=1;paused=FALSE;delayMs=250;now=1000;oldCount=0;
    uiLabel.name=L"Different";scan();assert(!invoked);uiLabel.name=L"A harmless reminder.";
    uiButton.enabled=0;scan();assert(!invoked);uiButton.enabled=1;
    uiDuplicate.offscreen=0;scan();assert(!invoked);uiDuplicate.offscreen=1;
    scan();now=1249;scan();assert(!invoked);
    now=1250;scan();assert(invoked==1&&clicks==initialClicks+1&&posted==nativePosted);scan();assert(invoked==1);
    dialog.visible=0;scan();dialog.visible=1;now=1300;scan();now=1400;uiLabel.name=L"Different";scan();uiLabel.name=L"A harmless reminder.";now=1500;scan();now=1749;scan();assert(invoked==1);now=1750;scan();assert(invoked==2);
    dialog.visible=0;scan();dialog.visible=1;delayMs=0;uiInvokeOK=0;scan();scan();assert(invoked==3&&failures==initialFailures+1&&posted==nativePosted);
    assert(!uiRoot.refs&&!uiArray.refs&&!uiLabel.refs&&!uiButton.refs&&!uiDuplicate.refs&&!uiCondition.refs&&!uiPattern.refs);
    uiaClose();assert(!automation.refs&&!comCount);
    puts("PASS: OBS/Qt scope, accessibility capture, exact name and message, unique enabled button, delay, one invocation, blocked invocation and COM cleanup.");
}
#undef SLOT
int main(void){
    Rule *r=&rules[0];ruleCount=1;delayMs=0;
    copy(r->exe,COUNT(r->exe),dialog.path);copy(r->windowClass,COUNT(r->windowClass),dialog.cls);copy(r->title,COUNT(r->title),dialog.text);copy(r->buttonClass,COUNT(r->buttonClass),button.cls);copy(r->buttonText,COUNT(r->buttonText),button.text);r->controlId=1;assert(messageFor(&dialog,r->message));assert(validRule(r));assert(uniqueButton(&dialog,r)==&button);
    /* Different message and executable must not match. */
    label.text=L"Delete everything?";scan();assert(posted==0);label.text=L"A harmless reminder.";
    dialog.path=L"C:\\Other.exe";scan();assert(posted==0);dialog.path=L"c:\\demo.EXE";
    /* Ambiguous and disabled buttons must not match. */
    duplicate.visible=1;scan();assert(posted==0);duplicate.visible=0;
    button.enabled=0;scan();assert(posted==0);button.enabled=1;
    /* Pause/picking suppress clicks. */
    paused=1;scan();assert(posted==0);paused=0;picking=1;scan();assert(posted==0);picking=0;
    scan();assert(posted==1&&clicks==1&&lastTarget==&dialog&&lastMsg==WM_COMMAND&&lastW==1&&lastL==(LPARAM)&button);
    scan();assert(posted==1);button.enabled=0;scan();button.enabled=1;scan();assert(posted==1);
    label.text=L"Temporary change";scan();label.text=L"A harmless reminder.";scan();assert(posted==1);
    dialog.visible=0;scan();dialog.visible=1;scan();assert(posted==2);
    dialog.visible=0;scan();dialog.visible=1;allowPost=0;scan();assert(blocked==1&&failures==1);scan();assert(blocked==1);
    dialog.visible=0;scan();dialog.visible=1;allowPost=1;dialog.cls=L"CustomDialog";copy(r->windowClass,COUNT(r->windowClass),dialog.cls);scan();assert(posted==3&&lastTarget==&button&&lastMsg==BM_CLICK);
    memcpy(&candidate,r,sizeof(Rule));assert(sameRule(&candidate,r));candidate.controlId=2;assert(sameDialog(&candidate,r)&&!sameRule(&candidate,r));
    /* Delay must be measured from first continuously matching scan. */
    dialog.visible=0;scan();dialog.visible=1;delayMs=250;now=100;scan();assert(posted==3);
    now=349;scan();assert(posted==3);now=350;scan();assert(posted==4);now=999;scan();assert(posted==4);
    /* A changing message or disabled button cancels the pending click. */
    dialog.visible=0;scan();dialog.visible=1;now=1000;scan();now=1100;label.text=L"Different";scan();label.text=L"A harmless reminder.";now=1150;scan();now=1399;scan();assert(posted==4);now=1400;scan();assert(posted==5);
    dialog.visible=0;scan();dialog.visible=1;now=1500;scan();now=1600;button.enabled=0;scan();button.enabled=1;now=1700;scan();now=1949;scan();assert(posted==5);now=1950;scan();assert(posted==6);
    /* Pause cancels pending timer but retains dispatched dialogs. */
    dialog.visible=0;scan();dialog.visible=1;now=2000;scan();paused=1;now=2200;scan();paused=0;now=2300;scan();now=2549;scan();assert(posted==6);now=2550;scan();assert(posted==7);
    paused=1;scan();paused=0;scan();assert(posted==7);
    /* A setting change cancels pending timers. */
    dialog.visible=0;scan();dialog.visible=1;now=2600;scan();clearPending();delayMs=100;now=2700;scan();assert(posted==7);now=2799;scan();assert(posted==7);now=2800;scan();assert(posted==8);
    /* Tick counter rollover: subtraction uses DWORD arithmetic. */
    dialog.visible=0;scan();dialog.visible=1;delayMs=250;now=0xfffffff0u;scan();now=233;scan();assert(posted==8);now=234;scan();assert(posted==9);
    {DWORD d;assert(parseDelay(L"0",&d)&&d==0);assert(parseDelay(L"600000",&d)&&d==600000);assert(!parseDelay(L"600001",&d));assert(!parseDelay(L"",&d));assert(!parseDelay(L"-1",&d));assert(!parseDelay(L"10x",&d));}
    testStorage();
    testAutostart();
    testQt();
    puts("PASS: exact matching, ambiguous/disabled targets, pause/picker, one attempt per visible dialog, retry after hide, blocked/standard/custom dispatch, duplicate rules, delay boundary, continuity, pause/reset, tick rollover and input validation.");return 0;
}
