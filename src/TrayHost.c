#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>

#define NAME L"lk_Screenshot"
#define TRAY (WM_APP+1)
enum { SETTINGS=1, EXIT_APP=2 };
static WCHAR executable[MAX_PATH];
static NOTIFYICONDATAW icon;
static HANDLE shell;
static HANDLE worker;
static BOOL settings, testing;

static HANDLE launch(const WCHAR *args, HANDLE output) {
    WCHAR cmd[32768];
    if (swprintf(cmd,32768,L"\"%ls\" %ls",executable,args)<0) return NULL;
    STARTUPINFOW si={.cb=sizeof(si)};
    PROCESS_INFORMATION pi;
    if (output) {
        si.dwFlags=STARTF_USESTDHANDLES;
        si.hStdOutput=output;
    }
    if (!CreateProcessW(executable,cmd,NULL,NULL,output!=NULL,0,NULL,NULL,&si,&pi)) {
        MessageBoxW(NULL,L"Could not launch lk_Screenshot.Worker.exe.",NAME,MB_ICONERROR);
        return NULL;
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

// The worker owns the JSON format and WPF key mapping. Read three (VK, modifiers) pairs.
static BOOL readKeys(BYTE keys[7]) {
    SECURITY_ATTRIBUTES sa={sizeof(sa),NULL,TRUE};
    HANDLE in,out;
    if (!CreatePipe(&in,&out,&sa,0)) return FALSE;
    SetHandleInformation(in,HANDLE_FLAG_INHERIT,0);
    HANDLE child=launch(L"--keys",out);
    CloseHandle(out);
    DWORD count=0;
    if (child) {
        if (WaitForSingleObject(child,15000)==WAIT_OBJECT_0)
            ReadFile(in,keys,7,&count,NULL);
        CloseHandle(child);
    }
    CloseHandle(in);
    return count==7;
}

static void releaseKeys(void) {
    for (int i=1;i<=3;i++) UnregisterHotKey(icon.hWnd,i);
}
static void restoreKeys(BOOL initial);
static void start(const WCHAR *args,BOOL editingSettings) {
    if (worker) return;
    settings=editingSettings;
    if (settings) releaseKeys();
    worker=launch(args,NULL);
    if (!worker && settings) restoreKeys(FALSE);
}
static void restoreKeys(BOOL initial) {
    BYTE keys[7];
    if (!readKeys(keys)) {
        MessageBoxW(NULL,L"Could not load shortcuts. Open Settings to retry.",NAME,MB_ICONERROR);
        return;
    }
    if (initial && !keys[6]) {
        start(testing?L"--settings --test-hotkeys":L"--settings",TRUE);
        return;
    }
    BOOL failed=FALSE;
    for (int i=0;i<3;i++) {
        UINT vk=testing?'7'+i:keys[2*i];
        UINT mods=testing?7:keys[2*i+1];
        if (!RegisterHotKey(icon.hWnd,i+1,mods|MOD_NOREPEAT,vk)) failed=TRUE;
    }
    if (failed) MessageBoxW(NULL,L"Some shortcuts are unavailable. Choose different shortcuts in Settings.",NAME,MB_ICONWARNING);
}
static BOOL CALLBACK workerWindow(HWND window,LPARAM closing) {
    DWORD pid;
    GetWindowThreadProcessId(window,&pid);
    if (pid==GetProcessId(worker) && IsWindowVisible(window)) {
        if (closing) PostMessageW(window,WM_CLOSE,0,0);
        else {
            if (IsIconic(window)) ShowWindow(window,SW_RESTORE);
            SetForegroundWindow(window);
        }
        return FALSE;
    }
    return TRUE;
}
static void showSettings(void) {
    if (worker) EnumWindows(workerWindow,FALSE);
    else start(testing?L"--settings --test-hotkeys":L"--settings",TRUE);
}
// Message-only windows do not receive the TaskbarCreated broadcast. Wait for
// the shell to exit, then restore the icon without polling while it is alive.
static void attachTray(void) {
    HWND desktop=GetShellWindow();
    DWORD pid=0;
    if (desktop) GetWindowThreadProcessId(desktop,&pid);
    if (!pid) return;
    HANDLE process=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if (!Shell_NotifyIconW(NIM_ADD,&icon) && !Shell_NotifyIconW(NIM_MODIFY,&icon)) {
        if (process) CloseHandle(process);
        return;
    }
    shell=process;
}

static UINT trayMenu(void) {
    // A popup menu needs a foreground owner only for the life of the menu.
    HWND owner=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",NULL,WS_POPUP,
                               0,0,0,0,NULL,NULL,GetModuleHandleW(NULL),NULL);
    if (!owner) return 0;
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING,SETTINGS,L"Settings");
    AppendMenuW(menu,MF_STRING,EXIT_APP,L"Exit");
    POINT pos;
    GetCursorPos(&pos);
    SetForegroundWindow(owner);
    UINT choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pos.x,pos.y,0,owner,NULL);
    DestroyMenu(menu);
    DestroyWindow(owner);
    return choice;
}
static LRESULT CALLBACK procedure(HWND window,UINT msg,WPARAM w,LPARAM l) {
    switch (msg) {
    case WM_HOTKEY:
        if (w==3) {
            HANDLE folder=launch(L"--folder",NULL);
            if (folder) CloseHandle(folder);
        } else if ((w==1 || w==2) && !worker) {
            FILETIME time;
            GetSystemTimeAsFileTime(&time);
            WCHAR args[64];
            swprintf(args,64,L"%ls %llu",w==1?L"--area":L"--full",
                     ((ULONGLONG)time.dwHighDateTime<<32)|time.dwLowDateTime);
            start(args,FALSE);
        }
        return 0;
    case TRAY:
        if (l==WM_LBUTTONDBLCLK) showSettings();
        if (l==WM_RBUTTONUP) {
            UINT selection=trayMenu();
            if (selection==SETTINGS) showSettings();
            if (selection==EXIT_APP) PostMessageW(window,WM_CLOSE,0,0);
        }
        return 0;
    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window,msg,w,l);
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE prev,PWSTR args,int show) {
    SetProcessDPIAware();
    DWORD n=GetModuleFileNameW(NULL,executable,MAX_PATH);
    if (!n || n>=MAX_PATH) return 1;
    WCHAR *file=wcsrchr(executable,L'\\')+1;
    if (wcscpy_s(file,MAX_PATH-(file-executable),NAME L".Worker.exe")) return 1;
    testing=!wcscmp(args,L"--test-hotkeys");
    if (*args && !testing) {
        HANDLE child=launch(args,NULL);
        if (!child) return 1;
        WaitForSingleObject(child,INFINITE);
        DWORD code=1;
        GetExitCodeProcess(child,&code);
        CloseHandle(child);
        return code;
    }
    HANDLE mutex=CreateMutexW(NULL,FALSE,testing?L"Local\\lkScreenshot.Prototype.Test":L"Local\\lkScreenshot.Prototype");
    if (!mutex || GetLastError()==ERROR_ALREADY_EXISTS) {
        MessageBoxW(NULL,L"lk_Screenshot is already running. Open Settings from the system tray.",NAME,MB_OK);
        return 1;
    }
    WNDCLASSW cls={.lpfnWndProc=procedure,.hInstance=instance,.lpszClassName=NAME};
    if (!RegisterClassW(&cls)) return 1;
    icon.cbSize=sizeof(icon);
    // Keep the resident host out of desktop enumeration and display broadcasts.
    icon.hWnd=CreateWindowW(NAME,NAME L" hotkeys",0,0,0,0,0,HWND_MESSAGE,NULL,instance,NULL);
    if (!icon.hWnd) return 1;
    icon.uID=1;
    icon.uCallbackMessage=TRAY;
    icon.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    icon.hIcon=LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0);
    wcscpy_s(icon.szTip,ARRAYSIZE(icon.szTip),NAME);
    attachTray();
    restoreKeys(TRUE);
    for (;;) {
        HANDLE events[2];
        DWORD count=0;
        if (worker) events[count++]=worker;
        if (shell) events[count++]=shell;
        DWORD result=MsgWaitForMultipleObjectsEx(count,events,shell?INFINITE:2000,
                                                  QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        if (result==WAIT_FAILED) break;
        if (result==WAIT_TIMEOUT) attachTray();
        else if (result<count && events[result]==shell) {
            CloseHandle(shell);
            shell=NULL;
            attachTray();
        } else if (result<count && events[result]==worker) {
            CloseHandle(worker);
            worker=NULL;
            if (settings) restoreKeys(FALSE);
        }
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
            if (msg.message==WM_QUIT) goto done;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
done:
    if (shell) CloseHandle(shell);
    if (worker) {
        EnumWindows(workerWindow,TRUE);
        CloseHandle(worker);
    }
    releaseKeys();
    Shell_NotifyIconW(NIM_DELETE,&icon);
    DestroyIcon(icon.hIcon);
    DestroyWindow(icon.hWnd);
    CloseHandle(mutex);
    return 0;
}
