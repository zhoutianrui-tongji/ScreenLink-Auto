#include <ApplicationServices/ApplicationServices.h>
#include <libproc.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
static CFMachPortRef tap;
static char reverseFile[4096];
static void switchSpace(int key, CGEventFlags original){
    CGEventRef down=CGEventCreateKeyboardEvent(NULL,key,true);
    CGEventRef up=CGEventCreateKeyboardEvent(NULL,key,false);
    if(down && up){
        CGEventFlags flags=kCGEventFlagMaskCommand|kCGEventFlagMaskSecondaryFn|kCGEventFlagMaskNumericPad;
        CGEventSetFlags(down,flags);CGEventSetFlags(up,original);
        CGEventPost(kCGHIDEventTap,down);CGEventPost(kCGHIDEventTap,up);
    }
    if(down)CFRelease(down);
    if(up)CFRelease(up);
}
static CGEventRef fix(CGEventTapProxy proxy,CGEventType type,CGEventRef event,void *ctx){
    if(type==kCGEventTapDisabledByTimeout || type==kCGEventTapDisabledByUserInput){
        CGEventTapEnable(tap,true);return event;
    }
    if(type!=kCGEventOtherMouseDown && type!=kCGEventOtherMouseUp)return event;
    int button=CGEventGetIntegerValueField(event,kCGMouseEventButtonNumber);
    if(button!=3 && button!=4)return event;
    pid_t pid=CGEventGetIntegerValueField(event,kCGEventSourceUnixProcessID);
    char path[PROC_PIDPATHINFO_MAXSIZE]={0};
    if(pid<=0 || proc_pidpath(pid,path,sizeof(path))<=0 ||
       strcmp(path,"/Applications/UURemote.app/Contents/Helpers/UURemoteServer"))return event;
    if(type==kCGEventOtherMouseDown){
        bool right=(button==4) ^ (access(reverseFile,F_OK)==0);
        switchSpace(right?124:123, CGEventGetFlags(event));
    }
    return NULL;
}
int main(void){
    snprintf(reverseFile,sizeof(reverseFile),"%s/Library/Preferences/local.sky.UUSideKeys.reverse",getenv("HOME"));
    setbuf(stdout,NULL);
    while(!(tap=CGEventTapCreate(kCGHIDEventTap,kCGHeadInsertEventTap,kCGEventTapOptionDefault,CGEventMaskBit(kCGEventOtherMouseDown)|CGEventMaskBit(kCGEventOtherMouseUp),fix,NULL))){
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
