; ---------------------------------------------------------------- Windows shell, foreground, network, autostart, power

; hide the taskbar (+Start); safe to call every second.
; The work area is left alone: Explorer reverts SPI_SETWORKAREA at once, so maximized (not fullscreen) apps keep a gap.
proc shell_hide uses ebx
        cmp     [shotMode],0
        jne     .done
        irps cls, _trayMain _traySecond {
          invoke FindWindow,cls,0
          test   eax,eax
          jz     @f
          mov    ebx,eax
          invoke IsWindowVisible,ebx
          test   eax,eax
          jz     @f
          invoke ShowWindow,ebx,SW_HIDE
        @@:
        }
.done:  ret
endp

proc shell_restore
        cmp     [shotMode],0
        jne     .done
        irps cls, _trayMain _traySecond {
          invoke FindWindow,cls,0
          test   eax,eax
          jz     @f
          invoke ShowWindow,eax,SW_SHOW
        @@:
        }
.done:  ret
endp

; a launched app was closed and only the desktop is left -> come back to the front
proc foreground_guard uses ebx
        invoke  GetForegroundWindow
        cmp     eax,[hwnd]
        je      .done
        mov     ebx,eax
        test    eax,eax
        jz      .grab
        invoke  GetClassName,ebx,clsBuf,64
        irps cls, _progman _workerw _trayMain {
          invoke lstrcmp,clsBuf,cls
          test   eax,eax
          jz     .grab
        }
        jmp     .done
.grab:  stdcall bring_front,ebx
.done:  ret
endp

; foreground lock: borrow the input queue of the current foreground thread (fg may be 0)
proc bring_front, fg
        invoke  GetCurrentThreadId
        mov     [myTid],eax
        xor     eax,eax
        cmp     [fg],0
        je      @f
        invoke  GetWindowThreadProcessId,[fg],0
@@:     mov     [fgTid],eax
        test    eax,eax
        jz      @f
        invoke  AttachThreadInput,[myTid],[fgTid],1
@@:     invoke  ShowWindow,[hwnd],SW_SHOW
        invoke  SetForegroundWindow,[hwnd]
        invoke  BringWindowToTop,[hwnd]
        cmp     [fgTid],0
        je      .done
        invoke  AttachThreadInput,[myTid],[fgTid],0
.done:  ret
endp

; ---- "close app" key (Settings: Кнопка «Назад»): long press closes a fullscreen tile app, short press goes to the app
; Own thread: Windows 7+ silently removes a WH_KEYBOARD_LL hook whose thread misses LowLevelHooksTimeout,
; and the main thread blocks on wallpaper decoding. Timer and replay live here; the close goes to the main window.
proc hook_thread, param
        invoke  SetWindowsHookEx,WH_KEYBOARD_LL,kb_hook,[hInst],0
        mov     [hkHook],eax
        ; one missed LowLevelHooksTimeout (paging after weeks of uptime) removes the hook without notice: renew it
        invoke  SetTimer,0,0,60000,0
        mov     [rehookTimer],eax
.loop:  invoke  GetMessage,hkMsg,0,0,0
        test    eax,eax
        jz      .done
        cmp     eax,-1
        je      .done
        cmp     [hkMsg.message],WM_TIMER
        jne     @f
        mov     eax,[hkMsg.wParam]
        cmp     eax,[rehookTimer]
        jne     .held
        cmp     [backDown],0                    ; never swap hooks while the key is held
        jne     .loop
        invoke  UnhookWindowsHookEx,[hkHook]
        invoke  SetWindowsHookEx,WH_KEYBOARD_LL,kb_hook,[hInst],0
        mov     [hkHook],eax
        jmp     .loop
.held:  invoke  KillTimer,0,[backTimer]         ; thread timer: held long enough
        mov     [backFired],1
        invoke  PostMessage,[hwnd],WM_BACK_CLOSE,0,0
        jmp     .loop
@@:     cmp     [hkMsg.message],WM_BACK_REPLAY
        jne     .loop
        call    back_replay
        jmp     .loop
.done:  ret
endp

; WH_KEYBOARD_LL on hook_thread. Only the mapped key over a fullscreen tile app is touched.
proc kb_hook uses ebx, code,wp,lp
        cmp     [code],0
        jl      .pass
        mov     ebx,[lp]                        ; KBDLLHOOKSTRUCT: vkCode, scanCode, flags, time
        mov     eax,[ebx]
        cmp     eax,[closeKey]
        jne     .pass
        cmp     [replayLeft],0                  ; our own replay (down + up) goes straight to the app;
        je      @f                              ; other injected keys count: phone remotes use SendInput
        test    dword [ebx+8],10h               ; LLKHF_INJECTED
        jz      @f
        dec     [replayLeft]
        jmp     .pass
@@:
        mov     eax,[wp]
        cmp     eax,WM_KEYUP
        je      .up
        cmp     eax,WM_SYSKEYUP
        je      .up
        cmp     [backDown],0                    ; auto-repeat while held
        jne     .eat
        call    back_target
        test    eax,eax
        jz      .pass
        mov     [backWnd],eax
        mov     eax,[ebx+4]
        mov     [backScan],eax
        mov     eax,[ebx+8]
        and     eax,1                           ; LLKHF_EXTENDED = KEYEVENTF_EXTENDEDKEY
        mov     [backExt],eax
        mov     [backDown],1
        mov     [backFired],0
        invoke  SetTimer,0,0,BACK_HOLD_MS,0
        mov     [backTimer],eax
.eat:   mov     eax,1
        ret
.up:    cmp     [backDown],0
        je      .pass
        mov     [backDown],0
        cmp     [backFired],0
        jne     .eat
        invoke  KillTimer,0,[backTimer]
        invoke  PostMessage,0,WM_BACK_REPLAY,0,0         ; to this thread: inject outside the hook
        jmp     .eat
.pass:  invoke  CallNextHookEx,0,[code],[wp],[lp]
        ret
endp

; short press: give the key back to the app
proc back_replay
        mov     [replayLeft],2
        mov     eax,[backExt]
        invoke  keybd_event,[closeKey],[backScan],eax,0
        mov     eax,[backExt]
        or      eax,KEYEVENTF_KEYUP
        invoke  keybd_event,[closeKey],[backScan],eax,0
        ret
endp

; held long enough: close the app window and come back
proc back_close                                 ; main thread (WM_BACK_CLOSE)
        invoke  PostMessage,[backWnd],WM_CLOSE,0,0
        stdcall bring_front,[backWnd]
        ret
endp

; eax = foreground window if it covers the screen and its exe is the command of a tile, else 0
proc back_target uses ebx esi edi
        locals
          rc   RECT
          pid  dd ?
          size dd ?
        endl
        invoke  GetForegroundWindow
        mov     ebx,eax
        test    eax,eax
        jz      .no
        cmp     eax,[hwnd]
        je      .no
        lea     eax,[rc]
        invoke  GetWindowRect,ebx,eax
        cmp     [rc.left],0
        jg      .no
        cmp     [rc.top],0
        jg      .no
        mov     eax,[rc.right]
        cmp     eax,[scrW]
        jl      .no
        mov     eax,[rc.bottom]
        cmp     eax,[scrH]
        jl      .no
        lea     eax,[pid]
        invoke  GetWindowThreadProcessId,ebx,eax
        invoke  OpenProcess,1000h,0,[pid]       ; PROCESS_QUERY_LIMITED_INFORMATION
        test    eax,eax
        jz      .no
        mov     esi,eax
        mov     [size],MAX_PATH
        lea     eax,[size]
        invoke  QueryFullProcessImageNameW,esi,0,hookBuf,eax
        mov     edi,eax
        invoke  CloseHandle,esi
        test    edi,edi
        jz      .no
        stdcall basename,hookBuf
        mov     edi,eax                         ; edi = exe name of the window
        xor     esi,esi
.t:     cmp     esi,[tileCount]
        jae     .no
        stdcall tile_ptr,esi
        lea     eax,[eax+TD_CMD]
        stdcall basename,eax
        invoke  lstrcmpi,eax,edi
        test    eax,eax
        jz      .yes
        inc     esi
        jmp     .t
.yes:   mov     eax,ebx
        ret
.no:    xor     eax,eax
        ret
endp

proc basename, p                                ; eax -> text after the last backslash
        mov     eax,[p]
        mov     ecx,eax
.l:     mov     dx,[ecx]
        test    dx,dx
        jz      .done
        add     ecx,2
        cmp     dx,'\'
        jne     .l
        mov     eax,ecx
        jmp     .l
.done:  ret
endp

; keyName = display name of the mapped key
proc key_name
        mov     eax,[closeKey]
        mov     ecx,keyNames
.l:     cmp     dword [ecx],0
        je      .num
        cmp     eax,[ecx]
        je      .named
        add     ecx,8
        jmp     .l
.named: invoke  lstrcpy,keyName,dword [ecx+4]
        ret
.num:   cinvoke wsprintf,keyName,s_fmtKey,eax
        ret
endp

; netState from the IPv4 adapter table: an adapter with a gateway is up; wired wins over Wi-Fi
proc net_check uses ebx esi
        mov     [adaptLen],ADAPT_MAX
        invoke  GetAdaptersInfo,adaptBuf,adaptLen
        mov     [netState],NET_NONE
        test    eax,eax
        jnz     .done
        mov     esi,adaptBuf
.a:     test    esi,esi
        jz      .done
        lea     ebx,[esi+472]                   ; IP_ADAPTER_INFO.GatewayList.IpAddress (char[16])
        cmp     byte [ebx],0
        je      .nx
        cmp     dword [ebx],'0.0.'              ; "0.0.0.0" = no gateway
        je      .nx
        mov     eax,[esi+416]                   ; Type
        cmp     eax,6                           ; MIB_IF_TYPE_ETHERNET
        jne     @f
        mov     [netState],NET_WIRED
        jmp     .done
@@:     cmp     eax,71                          ; IF_TYPE_IEEE80211
        jne     .nx
        mov     [netState],NET_WIFI
.nx:    mov     esi,[esi]                       ; Next
        jmp     .a
.done:  ret
endp

; ---- autostart: HKCU\...\Run\TVLauncher = "<exe>"
proc autostart_read
        locals
          hk dd ?
        endl
        mov     [autoOn],0
        lea     eax,[hk]
        invoke  RegOpenKeyEx,HKEY_CURRENT_USER,_runKey,0,KEY_QUERY_VALUE,eax
        test    eax,eax
        jnz     .done
        invoke  RegQueryValueEx,[hk],_runName,0,0,0,0
        test    eax,eax
        jnz     @f
        mov     [autoOn],1
@@:     invoke  RegCloseKey,[hk]
.done:  ret
endp

proc autostart_toggle
        locals
          hk dd ?
        endl
        lea     eax,[hk]
        invoke  RegOpenKeyEx,HKEY_CURRENT_USER,_runKey,0,KEY_QUERY_VALUE+KEY_SET_VALUE,eax
        test    eax,eax
        jnz     .done
        cmp     [autoOn],0
        je      .on
        invoke  RegDeleteValue,[hk],_runName
        jmp     .close
.on:    mov     word [pathBuf],'"'
        invoke  GetModuleFileName,0,pathBuf+2,MAX_PATH
        invoke  lstrcat,pathBuf,_quote
        invoke  lstrlen,pathBuf
        inc     eax
        shl     eax,1
        invoke  RegSetValueEx,[hk],_runName,0,REG_SZ,pathBuf,eax
.close: invoke  RegCloseKey,[hk]
        call    autostart_read
.done:  ret
endp

; ---- power
proc power_action, item
        locals
          tok dd ?
          tp  TOKEN_PRIVS
        endl
        invoke  GetCurrentProcess
        lea     edx,[tok]
        invoke  OpenProcessToken,eax,TOKEN_ADJUST_PRIVILEGES_+TOKEN_QUERY_,edx
        test    eax,eax
        jz      .go
        lea     eax,[tp.luid]
        invoke  LookupPrivilegeValue,0,_shutdownPriv,eax
        mov     [tp.count],1
        mov     [tp.attr],SE_PRIVILEGE_ENABLED_
        lea     eax,[tp]
        invoke  AdjustTokenPrivileges,[tok],0,eax,0,0,0
        invoke  CloseHandle,[tok]
.go:    cmp     [item],IT_SLEEP
        jne     @f
        invoke  SetSuspendState,0,0,0
        ret
@@:     mov     eax,EWX_POWEROFF+EWX_FORCEIFHUNG_
        cmp     [item],IT_REBOOT
        jne     @f
        mov     eax,EWX_REBOOT_+EWX_FORCEIFHUNG_
@@:     invoke  ExitWindowsEx,eax,80000000h      ; SHTDN_REASON_FLAG_PLANNED
        ret
endp
