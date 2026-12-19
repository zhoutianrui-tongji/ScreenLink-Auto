#include <ApplicationServices/ApplicationServices.h>
#include <libproc.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
static CFMachPortRef tap;
static CGEventRef fix(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void *ctx){
    if(type==kCGEventTapDisabledByTimeout || type==kCGEventTapDisabledByUserInput){
        CGEventTapEnable(tap,true);
        return event;
    }
    if(type!=kCGEventKeyDown)return event;
    int key=CGEventGetIntegerValueField(event,kCGKeyboardEventKeycode);
    if(key!=123 && key!=124)return event;
    CGEventFlags flags=CGEventGetFlags(event);
    if(flags!=0x20100000ULL)return event;
    pid_t pid=CGEventGetIntegerValueField(event,kCGEventSourceUnixProcessID);
    if(pid>0){
        char path[PROC_PIDPATHINFO_MAXSIZE]={0};
        const char *prefix="/Applications/UURemote.app/";
        if(proc_pidpath(pid,path,sizeof(path))<=0 || strncmp(path,prefix,strlen(prefix)))return event;
    }
    CGEventSetFlags(event,flags|kCGEventFlagMaskSecondaryFn|kCGEventFlagMaskNumericPad);
    return event;
}
int main(void){
    setbuf(stdout,NULL);
    while(!(tap=CGEventTapCreate(kCGHIDEventTap,kCGHeadInsertEventTap,kCGEventTapOptionDefault,CGEventMaskBit(kCGEventKeyDown),fix,NULL))){
        static int warned;
        if(!warned++){puts("Waiting for Accessibility permission");}
        sleep(4);
    }
    CFRunLoopSourceRef src=CFMachPortCreateRunLoopSource(NULL,tap,0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(),src,kCFRunLoopCommonModes);
    CGEventTapEnable(tap,true);
    puts("Ready");
    while(CFMachPortIsValid(tap)){
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,10,false);
        if(!CGEventTapIsEnabled(tap))CGEventTapEnable(tap,true);
    }
    return 1;
}
