/* Small Windows 7 UI Automation client for Qt/OBS buttons.
   Uses the original COM interfaces (not IUIAutomation2 or newer). */
typedef struct UiaObject UiaObject;
typedef void (WINAPI *UiaSlot)(void);
struct UiaObject { const UiaSlot *vt; };
/* Slots are from the published Windows UI Automation COM interfaces,
   including the first three IUnknown entries. */
#define UIA_CALL(o, slot, ...) ((LONG (WINAPI *)(UiaObject*, __VA_ARGS__))((o)->vt[slot]))
static const GUID uiaClass={0xff48dba4,0x60ef,0x4201,{0xaa,0x87,0x54,0x10,0x3e,0xef,0x59,0x4e}};
static const GUID uiaInterface={0x30cbe57d,0xd9d0,0x452a,{0xab,0x13,0x7a,0xc5,0xac,0x48,0x25,0xee}};
static const GUID uiaInvokeInterface={0xfb377fbe,0x8ea6,0x46d5,{0x9c,0x73,0x64,0x99,0x64,0x2d,0x30,0x59}};
#define UIA_BUTTON 50000
#define UIA_TEXT 50020
#define UIA_INVOKE 10000
#define UIA_DESCENDANTS 4
#define UIA_RULE_CLASS L"UIAutomation.Button"
static UiaObject *uia;
static BOOL uiaInitialized;
static void uiaRelease(UiaObject *o) { if(o)((unsigned long (WINAPI *)(UiaObject*))o->vt[2])(o); }
static BOOL uiaOpen(void) {
    if(uia)return TRUE;
    if(!uiaInitialized) {
        if(CoInitializeEx(NULL,0)<0)return FALSE; /* COINIT_MULTITHREADED */
        uiaInitialized=TRUE;
    }
    return CoCreateInstance(&uiaClass,NULL,1,&uiaInterface,(void**)&uia)>=0&&uia!=NULL; /* CLSCTX_INPROC_SERVER */
}
static void uiaClose(void) {
    uiaRelease(uia);uia=NULL;
    if(uiaInitialized){CoUninitialize();uiaInitialized=FALSE;}
}
static BOOL obsQtWindow(const WCHAR *exe,const WCHAR *cls) {
    const WCHAR *name=baseName(exe);
    return prefix(cls,L"Qt5")&&(eqi(name,L"obs32.exe")||eqi(name,L"obs64.exe")||eqi(name,L"obs.exe"));
}
static BOOL uiaRule(const Rule *r) { return eq(r->buttonClass,UIA_RULE_CLASS); }
static BOOL uiaName(UiaObject *element,WCHAR *name,unsigned cap) {
    WCHAR *s=NULL;unsigned n;BOOL ok=FALSE;
    if(UIA_CALL(element,23,WCHAR**)(element,&s)>=0) { /* CurrentName */
        n=SysStringLen(s);
        if(n<cap-1&&(!n||(s&&length(s)==n))) {if(n)copy(name,cap,s);else name[0]=0;ok=TRUE;}
    }
    SysFreeString(s);return ok;
}
static BOOL uiaButtonInfo(UiaObject *element,DWORD pid,BOOL *enabled) {
    int type=0,process=0;BOOL offscreen=TRUE;
    return UIA_CALL(element,20,int*)(element,&process)>=0&&(DWORD)process==pid&&
        UIA_CALL(element,21,int*)(element,&type)>=0&&type==UIA_BUTTON&&
        UIA_CALL(element,38,BOOL*)(element,&offscreen)>=0&&!offscreen&&
        UIA_CALL(element,28,BOOL*)(element,enabled)>=0;
}
/* Rebuild the exact text signature and locate one visible button by its name.
   A picked element must be the same element as the unique descendant match.
   No mouse coordinates are stored, and an unavailable provider fails closed. */
static BOOL uiaFindButton(HWND root,DWORD pid,const POINT *point,WCHAR *pickedName,
                          const WCHAR *wanted,WCHAR *message,UiaObject **pattern) {
    UiaObject *window=NULL,*condition=NULL,*elements=NULL,*picked=NULL,*item=NULL,*match=NULL;
    int i,n=0,type,process,matches=0;unsigned used=0,k;BOOL offscreen,enabled,same=FALSE,ok=FALSE;
    WCHAR name[1024];
    *pattern=NULL;message[0]=0;
    if(!uiaOpen())return FALSE;
    if(point) {
        if(UIA_CALL(uia,7,POINT,UiaObject**)(uia,*point,&picked)<0||!picked||
           !uiaButtonInfo(picked,pid,&enabled)||!enabled||!uiaName(picked,pickedName,512)||!pickedName[0])goto done;
        wanted=pickedName;
    }
    if(!wanted||!wanted[0]||UIA_CALL(uia,6,HWND,UiaObject**)(uia,root,&window)<0||!window||
       UIA_CALL(window,20,int*)(window,&process)<0||(DWORD)process!=pid||
       UIA_CALL(uia,21,UiaObject**)(uia,&condition)<0||!condition|| /* CreateTrueCondition */
       UIA_CALL(window,6,int,UiaObject*,UiaObject**)(window,UIA_DESCENDANTS,condition,&elements)<0||!elements||
       UIA_CALL(elements,3,int*)(elements,&n)<0||n<1||n>512)goto done;
    for(i=0;i<n;i++) {
        if(UIA_CALL(elements,4,int,UiaObject**)(elements,i,&item)<0||!item||
           UIA_CALL(item,21,int*)(item,&type)<0)goto done;
        if(type==UIA_BUTTON||type==UIA_TEXT) {
            if(UIA_CALL(item,20,int*)(item,&process)<0||UIA_CALL(item,38,BOOL*)(item,&offscreen)<0)goto done;
            if((DWORD)process==pid&&!offscreen) {
                if(!uiaName(item,name,COUNT(name)))goto done;
                if(type==UIA_TEXT) {
                    k=length(name);
                    if(k) {if(used+k+2>=MAX_MESSAGE)goto done;if(used)message[used++]=31;copy(message+used,MAX_MESSAGE-used,name);used+=k;}
                } else if(eq(name,wanted)) {
                    if(++matches>1)goto done;
                    match=item;item=NULL;
                }
            }
        }
        uiaRelease(item);item=NULL;
    }
    if(matches!=1||!uiaButtonInfo(match,pid,&enabled)||!enabled)goto done;
    if(picked&&(UIA_CALL(uia,3,UiaObject*,UiaObject*,BOOL*)(uia,picked,match,&same)<0||!same))goto done;
    if(UIA_CALL(match,14,int,const GUID*,void**)(match,UIA_INVOKE,&uiaInvokeInterface,(void**)pattern)<0||!*pattern)goto done;
    ok=TRUE;
done:
    if(!ok){uiaRelease(*pattern);*pattern=NULL;}
    uiaRelease(item);uiaRelease(match);uiaRelease(picked);uiaRelease(elements);uiaRelease(condition);uiaRelease(window);
    return ok;
}
static BOOL uiaInvoke(UiaObject *pattern) {
    /* IUIAutomationInvokePattern::Invoke, after IUnknown. */
    return ((LONG (WINAPI *)(UiaObject*))pattern->vt[3])(pattern)==0;
}
#undef UIA_CALL
