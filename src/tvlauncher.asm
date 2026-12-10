; TV Launcher - fullscreen launcher for a Windows 10 mini-PC on a TV (flat assembler 1.73, PE32, WinAPI + GDI+).
; Spec: docs/SPEC.md, look: docs/DESIGN.md.
; Build: build.cmd  (uses d:\data\ai\projects\.tools\fasm)
; Network check: tvlauncher.exe /fetch N  downloads Bing image of day N-1 (1 = today) to wallpapers\, exit code 2 new / 1 had it / 0 failed
; Self-check: tvlauncher.exe /selftest  -> exit code = failed checks (JSON parser, color/easing math, filters)
;             tvlauncher.exe /shot out.png [/sheet]  renders one frame to PNG and exits (no taskbar changes).
;             From Git Bash set MSYS_NO_PATHCONV=1, or "/shot" is turned into a path and the launcher starts for real.

format PE GUI 6.0
entry start

include 'encoding\utf8.inc'
include 'win32wx.inc'
include 'defs.inc'

; ---------------------------------------------------------------- constants
MAXT        = 8                 ; max tiles
COLS        = 5                 ; tiles per shelf row
TD_NAME     = 0                 ; tile text record: name[64] cmd[260] args[512] icon[260] (wchar)
TD_CMD      = 128
TD_ARGS     = 648
TD_ICON     = 1672
TD_SIZE     = 2192
NAME_LEN    = 64
CMD_LEN     = 260
ARGS_LEN    = 512
ICON_LEN    = 260

MODE_HOME   = 0
MODE_SHEET  = 1
MODE_CONFIRM = 2

WP_FILE     = 0
WP_FOLDER   = 1
WP_BING     = 2

NET_NONE    = 0
NET_WIFI    = 1
NET_WIRED   = 2

; settings sheet items
IT_SRC      = 1
IT_PICK     = 2
IT_INT      = 3
IT_NEXT     = 4
IT_TILES    = 5
IT_AUTO     = 6
IT_CONFIG   = 7
IT_EXIT     = 8
IT_KEY      = 9                 ; "close app" key mapping (rows must stay below IT_SLEEP)
IT_ADBLOCK  = 10
IT_UPDATE   = 11
IT_SLEEP    = 12
IT_REBOOT   = 13
IT_OFF      = 14
MAXITEMS    = 15

TIMER_SEC   = 1
TIMER_ANIM  = 2
BACK_HOLD_MS = 700              ; long press of the "close app" key
VK_BACK_DEF = 0A6h              ; VK_BROWSER_BACK: the Back button of most TV remotes / air mice
WM_BACK_REPLAY = 8000h + 2      ; WM_APP+2 (hook thread): short press, give the key back to the app
WM_BACK_CLOSE = 8000h + 3       ; WM_APP+3 (main window): long press, close the app
WM_BING_DONE = 8000h + 1        ; WM_APP+1: wParam = yyyymmdd, lParam = ok (0 fail, 1 had it, 2 new) | idx shl 8
HOTKEY_QUIT = 1
BING_JSON_MAX = 16384
ADAPT_MAX   = 16384

HTCLIENT_   = 1
DIB_RGB     = 0
SRCCOPY_    = 0CC0020h
SPI_GETCLIENTAREAANIMATION = 1042h

; GDI+
UnitPixel           = 2
SmoothingAntiAlias  = 4
TextHintAAGridFit   = 3
InterpHQBicubic     = 7
MatrixOrderAppend   = 1
AlignNear           = 0
AlignCenter         = 1
AlignFar            = 2
StrFmtNoWrap        = 1000h
PixFmt32ARGB        = 26200Ah
LineJoinRound       = 2

; colors (ARGB)
C_FG        = 0FFF8FAFCh
C_MUTED     = 0FFCBD5E1h
C_ACCENT    = 0FFE11D48h
C_DANGER    = 0FFEF4444h
C_WHITE     = 0FFFFFFFFh
C_SHEET     = 0F00C0C0Dh
C_HDRBAND   = 2EE11D48h        ; settings group title band: accent tint, unlike the white focus row
C_GLASS     = 1AFFFFFFh
C_GLASSLINE = 38FFFFFFh
C_PILL      = 59000000h
C_TRACKOFF  = 0FF475569h

macro i2f dst,src
{ push src
  fild dword [esp]
  fstp dword [dst]
  add esp,4 }

; ================================================================ code
section '.text' code readable executable

start:
        invoke  GetModuleHandle,0
        mov     [hInst],eax
        call    init_paths
        call    parse_cmdline
        cmp     [selfTest],0
        je      @f
        call    self_test
        invoke  ExitProcess,eax
@@:     cmp     [fetchIdx],0
        je      @f
        mov     eax,[fetchIdx]                  ; /fetch N: download Bing day N-1 now, exit code = ok
        dec     eax
        stdcall bing_thread,eax
        invoke  ExitProcess,eax
@@:

        cmp     [shotMode],0
        jne     .single_ok
        invoke  CreateMutex,0,0,_mutex
        invoke  GetLastError
        cmp     eax,ERROR_ALREADY_EXISTS
        jne     .single_ok
        invoke  FindWindow,_wclass,0            ; second start: activate the running one
        test    eax,eax
        jz      .exit0
        invoke  SetForegroundWindow,eax
.exit0: invoke  ExitProcess,0
.single_ok:
        invoke  CoInitializeEx,0,2              ; COINIT_APARTMENTTHREADED (folder picker)
        invoke  GdiplusStartup,gdipToken,gdipInput,0
        invoke  GetTickCount
        mov     [rndSeed],eax
        invoke  SystemParametersInfo,SPI_GETCLIENTAREAANIMATION,0,animOn,0

        call    config_load
        invoke  GetSystemMetrics,SM_CXSCREEN
        mov     [scrW],eax
        invoke  GetSystemMetrics,SM_CYSCREEN
        mov     [scrH],eax
        call    metrics_init                    ; sizes, fonts, cursor, surfaces
        call    tiles_load_visuals
        call    layout_home
        call    net_check
        call    wallpaper_initial

        mov     [wc.cbSize],sizeof.WNDCLASSEX
        mov     [wc.lpfnWndProc],WindowProc
        mov     eax,[hInst]
        mov     [wc.hInstance],eax
        mov     [wc.lpszClassName],_wclass
        invoke  LoadIcon,eax,1                  ; eax = hInst: Alt+Tab / taskbar icon
        mov     [wc.hIcon],eax
        invoke  RegisterClassEx,wc
        invoke  CreateWindowEx,0,_wclass,_title,WS_POPUP,0,0,[scrW],[scrH],0,0,[hInst],0
        mov     [hwnd],eax

        cmp     [shotMode],0
        je      .live
        cmp     [shotSheet],0
        je      @f
        mov     [mode],MODE_SHEET
        mov     [sheetProg],1000
        call    sheet_layout
@@:     mov     eax,[focus]
        mov     [tileProg+eax*4],1000
        call    render
        invoke  GdipCreateBitmapFromHBITMAP,[back.hbm],0,tmpImg
        invoke  GdipSaveImageToFile,[tmpImg],shotPath,pngClsid,0
        mov     ebx,eax                         ; exit code = GDI+ status (0 = ok)
        invoke  GdipDisposeImage,[tmpImg]
        invoke  ExitProcess,ebx

.live:
        invoke  SetUnhandledExceptionFilter,crash_filter
        call    shell_hide
        invoke  RegisterHotKey,[hwnd],HOTKEY_QUIT,MOD_CONTROL+MOD_ALT,'Q'
        invoke  CreateThread,0,0,hook_thread,0,0,0     ; keyboard hook off the main thread (see hook_thread)
        invoke  CloseHandle,eax
        invoke  SetTimer,[hwnd],TIMER_SEC,1000,0
        invoke  ShowWindow,[hwnd],SW_SHOW
        invoke  SetForegroundWindow,[hwnd]
        call    ini_stamp

.msg_loop:
        invoke  GetMessage,msg,0,0,0
        test    eax,eax
        jz      .quit
        invoke  TranslateMessage,msg
        invoke  DispatchMessage,msg
        jmp     .msg_loop
.quit:
        invoke  GdiplusShutdown,[gdipToken]
        invoke  ExitProcess,0

; ---------------------------------------------------------------- window procedure
proc WindowProc uses ebx esi edi, hwin,umsg,wparam,lparam
        mov     eax,[umsg]
        cmp     eax,WM_PAINT
        je      .paint
        cmp     eax,WM_ERASEBKGND
        je      .ret1
        cmp     eax,WM_SETCURSOR
        je      .setcursor
        cmp     eax,WM_MOUSEMOVE
        je      .mousemove
        cmp     eax,WM_LBUTTONDOWN
        je      .ldown
        cmp     eax,WM_LBUTTONUP
        je      .lbutton
        cmp     eax,WM_RBUTTONUP
        je      .rbutton
        cmp     eax,WM_KEYDOWN
        je      .keydown
        cmp     eax,WM_TIMER
        je      .timer
        cmp     eax,WM_ACTIVATEAPP
        je      .activate
        cmp     eax,WM_HOTKEY
        je      .quitapp
        cmp     eax,WM_CLOSE
        je      .quitapp
        cmp     eax,WM_SYSCOMMAND
        je      .syscmd
        cmp     eax,WM_DISPLAYCHANGE
        je      .display
        cmp     eax,WM_BING_DONE
        je      .bing
        cmp     eax,WM_BACK_CLOSE
        je      .backclose
        cmp     eax,WM_DESTROY
        je      .destroy
.default:
        invoke  DefWindowProc,[hwin],[umsg],[wparam],[lparam]
        ret

.paint:
        invoke  BeginPaint,[hwin],ps
        call    render
        invoke  BitBlt,[ps.hdc],0,0,[scrW],[scrH],[back.hdc],0,0,SRCCOPY_
        invoke  EndPaint,[hwin],ps
        jmp     .ret0

.setcursor:
        mov     eax,[lparam]
        cmp     ax,HTCLIENT_
        jne     .default
        invoke  SetCursor,[hCursor]
        jmp     .ret1

.mousemove:
        mov     eax,[lparam]
        cmp     eax,[lastMouse]                 ; Windows re-sends moves when content changes under a still cursor:
        je      .ret0                           ; only real movement may take focus from the remote
        mov     [lastMouse],eax
        movsx   eax,word [lparam]
        movsx   edx,word [lparam+2]
        stdcall hit_test,eax,edx
        cmp     eax,-1
        je      .ret0
        stdcall set_focus,eax
        jmp     .ret0

.ldown: mov     [mouseDown],1
        jmp     .ret0

.lbutton:
        cmp     [mouseDown],0                   ; the press began in a dialog that just closed: ignore
        je      .ret0
        mov     [mouseDown],0
        movsx   eax,word [lparam]
        movsx   edx,word [lparam+2]
        stdcall hit_test,eax,edx
        cmp     eax,-1
        je      .outside
        stdcall set_focus,eax
        call    activate_focused
        jmp     .ret0
.outside:                                       ; click off the sheet/card closes it
        cmp     [mode],MODE_CONFIRM
        jne     @f
        movsx   eax,word [lparam]
        movsx   edx,word [lparam+2]
        invoke  PtInRect,cardRect,eax,edx
        test    eax,eax
        jnz     .ret0
        call    confirm_close
        jmp     .ret0
@@:     cmp     [mode],MODE_SHEET
        jne     .ret0
        movsx   eax,word [lparam]
        mov     ecx,[scrW]
        sub     ecx,[uSheetW]
        cmp     eax,ecx
        jge     .ret0                           ; empty space inside the panel
        call    sheet_close
        jmp     .ret0

.rbutton:
        cmp     [mode],MODE_HOME
        jne     .ret0
        movsx   eax,word [lparam]
        movsx   edx,word [lparam+2]
        stdcall hit_test,eax,edx
        cmp     eax,[tileCount]
        jae     .ret0                            ; also catches -1
        stdcall editor_open,eax
        jmp     .ret0

.keydown:
        test    [lparam],40000000h              ; auto-repeat of a held key: never launch twice
        jz      @f
        cmp     [wparam],VK_RETURN
        je      .ret0
@@:     stdcall on_key,[wparam]
        jmp     .ret0

.timer:
        cmp     [wparam],TIMER_ANIM
        jne     @f
        call    anim_tick
        jmp     .ret0
@@:     call    sec_tick
        jmp     .ret0

.activate:
        cmp     [wparam],0
        je      .ret0
        call    shell_hide                      ; explorer may have shown it again
        call    ini_check_reload
        jmp     .ret0

.syscmd:                                        ; Alt+F4 meant for a closed app must not quit the launcher;
        mov     eax,[wparam]                    ; WM_CLOSE itself still quits (the updater sends it)
        and     eax,0FFF0h
        cmp     eax,SC_CLOSE
        jne     .default
        jmp     .ret0

.display:
        movzx   eax,word [lparam]
        movzx   edx,word [lparam+2]
        stdcall on_resize,eax,edx
        jmp     .ret0

.bing:
        stdcall bing_done,[wparam],[lparam]
        jmp     .ret0

.backclose:
        call    back_close
        jmp     .ret0

.quitapp:
        call    app_quit
        jmp     .ret0

.destroy:
        invoke  PostQuitMessage,0
.ret0:  xor     eax,eax
        ret
.ret1:  mov     eax,1
        ret
endp

; ---------------------------------------------------------------- input
; focus index meaning: home: 0..n-1 tiles, n = gear; sheet: index into items[]; confirm: 0 = No, 1 = Yes
proc on_key uses ebx, vk
        mov     eax,[vk]
        cmp     [keyLearn],0
        je      .mapped
        cmp     eax,VK_RETURN                   ; OK and arrows drive the launcher: never take them
        je      .done
        cmp     eax,VK_LEFT
        jb      @f
        cmp     eax,VK_DOWN
        jbe     .done
@@:     mov     [closeKey],eax                  ; learning: this key becomes the "close app" key
        mov     [keyLearn],0
        call    config_save
        call    redraw
        jmp     .done
.mapped:
        cmp     eax,[closeKey]                  ; in the launcher it works like Esc
        jne     @f
        mov     eax,VK_ESCAPE
@@:        cmp     [mode],MODE_HOME
        je      .home
        cmp     [mode],MODE_SHEET
        je      .sheet
        ; confirm
        cmp     eax,VK_ESCAPE
        je      .confirm_cancel
        cmp     eax,VK_RETURN
        je      .enter
        cmp     eax,VK_LEFT
        jb      .done
        cmp     eax,VK_DOWN
        ja      .done
        mov     eax,[focus]
        xor     eax,1
        stdcall set_focus,eax
        jmp     .done
.confirm_cancel:
        call    confirm_close
        jmp     .done

.home:
        mov     ebx,[tileCount]                 ; ebx = gear index
        cmp     eax,VK_RETURN
        je      .enter
        cmp     eax,VK_APPS
        je      .open_sheet
        cmp     eax,VK_LEFT
        je      .h_left
        cmp     eax,VK_RIGHT
        je      .h_right
        cmp     eax,VK_UP
        je      .h_up
        cmp     eax,VK_DOWN
        je      .h_down
        jmp     .done
.h_left:
        mov     eax,[focus]
        test    eax,eax
        jz      .done
        dec     eax
        stdcall set_focus,eax
        jmp     .done
.h_right:
        mov     eax,[focus]
        cmp     eax,ebx
        jae     .done
        inc     eax
        stdcall set_focus,eax
        jmp     .done
.h_up:
        mov     eax,[focus]
        cmp     eax,ebx
        je      .done
        sub     eax,COLS
        jns     @f
        mov     eax,ebx                         ; top row -> gear
@@:     stdcall set_focus,eax
        jmp     .done
.h_down:
        mov     eax,[focus]
        cmp     eax,ebx
        jne     @f
        stdcall set_focus,0                     ; gear -> first tile
        jmp     .done
@@:     push    eax
        lea     eax,[ebx-1]
        xor     edx,edx
        mov     ecx,COLS
        div     ecx
        imul    ecx,eax,COLS                    ; ecx = first tile of the last row
        pop     eax
        cmp     eax,ecx
        jae     .done                           ; already on the last row
        add     eax,COLS
        lea     ecx,[ebx-1]
        cmp     eax,ecx
        jbe     @f
        mov     eax,ecx                         ; shorter row below: its last tile
@@:     stdcall set_focus,eax
        jmp     .done
.open_sheet:
        call    sheet_open
        jmp     .done

.sheet:
        cmp     eax,VK_ESCAPE
        je      .s_close
        cmp     eax,VK_RETURN
        je      .enter
        mov     ecx,[focus]
        mov     edx,[items+ecx*4]
        cmp     eax,VK_LEFT
        je      .s_left
        cmp     eax,VK_RIGHT
        je      .s_right
        cmp     eax,VK_UP
        je      .s_prev
        cmp     eax,VK_DOWN
        je      .s_next
        jmp     .done
.s_left:
        cmp     edx,IT_SRC
        je      .sel_left
        cmp     edx,IT_INT
        je      .sel_left
        jmp     .s_prev
.s_right:
        cmp     edx,IT_SRC
        je      .sel_right
        cmp     edx,IT_INT
        je      .sel_right
        jmp     .s_next
.sel_left:
        stdcall selector_step,edx,-1
        jmp     .done
.sel_right:
        stdcall selector_step,edx,1
        jmp     .done
.s_prev:
        mov     eax,[focus]
        test    eax,eax
        jz      .done
        dec     eax
        stdcall set_focus,eax
        jmp     .done
.s_next:
        mov     eax,[focus]
        inc     eax
        cmp     eax,[itemCount]
        jae     .done
        stdcall set_focus,eax
        jmp     .done
.s_close:
        call    sheet_close
        jmp     .done
.enter:
        call    activate_focused
.done:  ret
endp

proc set_focus, idx
        mov     eax,[idx]
        cmp     eax,[focus]
        je      .same
        mov     [focus],eax
        call    anim_start
        call    redraw
.same:  ret
endp

proc activate_focused uses ebx esi
        mov     eax,[focus]
        cmp     [mode],MODE_HOME
        jne     .not_home
        cmp     eax,[tileCount]
        jae     .gear
        stdcall tile_launch,eax
        ret
.gear:  call    sheet_open
        ret
.not_home:
        cmp     [mode],MODE_CONFIRM
        jne     .sheet
        test    eax,eax
        jz      .no
        call    shell_restore                   ; leave Windows tidy before power-off
        stdcall power_action,[confirmItem]
        ret
.no:    call    confirm_close
        ret
.sheet:
        mov     ebx,[items+eax*4]
        cmp     ebx,IT_SRC
        je      .sel
        cmp     ebx,IT_INT
        je      .sel
        cmp     ebx,IT_PICK
        je      .pick
        cmp     ebx,IT_NEXT
        je      .next
        cmp     ebx,IT_TILES
        je      .tiles
        cmp     ebx,IT_AUTO
        je      .auto
        cmp     ebx,IT_CONFIG
        je      .config
        cmp     ebx,IT_EXIT
        je      .exit
        cmp     ebx,IT_SLEEP
        je      .sleep
        cmp     ebx,IT_KEY
        je      .key
        cmp     ebx,IT_ADBLOCK
        je      .adblock
        cmp     ebx,IT_UPDATE
        je      .update
        ; reboot / off: ask first
        mov     [confirmItem],ebx
        mov     eax,[focus]
        mov     [sheetFocusSave],eax
        mov     [mode],MODE_CONFIRM
        mov     [focus],0                       ; "No" is the default
        call    redraw
        ret
.sel:   stdcall selector_step,ebx,1
        ret
.pick:  call    wallpaper_pick_dialog
        ret
.next:  call    wallpaper_advance
        ret
.tiles: stdcall editor_open,0
        ret
.auto:  call    autostart_toggle
        call    redraw
        ret
.config:
        call    config_open_notepad
        ret
.exit:  call    app_quit
        ret
.sleep: stdcall power_action,IT_SLEEP
        ret
.key:   mov     [keyLearn],1                    ; the next key pressed is taken (on_key)
        call    redraw
        ret
.adblock:
        call    adblock_run
        ret
.update:
        call    update_run
        ret
endp

; returns focus index under (x,y) for the current mode, or -1
proc hit_test uses ebx esi, x,y
        mov     eax,[x]
        mov     edx,[y]
        cmp     [mode],MODE_HOME
        jne     .sheet
        xor     ebx,ebx
.tiles: cmp     ebx,[tileCount]
        jae     .gear
        mov     ecx,[tileX+ebx*4]
        cmp     eax,ecx
        jl      .tnext
        add     ecx,[uTile]
        cmp     eax,ecx
        jge     .tnext
        mov     ecx,[tileY+ebx*4]
        cmp     edx,ecx
        jl      .tnext
        add     ecx,[uTile]
        cmp     edx,ecx
        jge     .tnext
        mov     eax,ebx
        ret
.tnext: inc     ebx
        jmp     .tiles
.gear:  invoke  PtInRect,gearRect,eax,edx
        test    eax,eax
        jz      .none
        mov     eax,[tileCount]
        ret
.sheet: cmp     [mode],MODE_CONFIRM
        je      .confirm
        mov     ecx,[scrW]
        sub     ecx,[uSheetW]
        sub     eax,ecx                         ; x relative to the sheet
        js      .none
        xor     ebx,ebx
.items: cmp     ebx,[itemCount]
        jae     .none
        mov     ecx,[itX+ebx*4]
        cmp     eax,ecx
        jl      .inext
        add     ecx,[itW+ebx*4]
        cmp     eax,ecx
        jge     .inext
        mov     ecx,[itY+ebx*4]
        cmp     edx,ecx
        jl      .inext
        add     ecx,[itH+ebx*4]
        cmp     edx,ecx
        jge     .inext
        mov     eax,ebx
        ret
.inext: inc     ebx
        jmp     .items
.confirm:
        mov     esi,eax
        invoke  PtInRect,btnNoRect,esi,edx
        test    eax,eax
        jz      @f
        xor     eax,eax
        ret
@@:     mov     edx,[y]
        invoke  PtInRect,btnYesRect,esi,edx
        test    eax,eax
        jz      .none
        mov     eax,1
        ret
.none:  or      eax,-1
        ret
endp

; ---------------------------------------------------------------- sheet state
proc sheet_open
        call    autostart_read
        call    sheet_layout
        mov     [mode],MODE_SHEET
        mov     [focus],0
        mov     [sheetTarget],1000
        call    anim_start
        call    redraw
        ret
endp

proc sheet_close
        mov     [keyLearn],0
        mov     [mode],MODE_HOME
        mov     eax,[tileCount]
        mov     [focus],eax                     ; back on the gear
        mov     [sheetTarget],0
        call    anim_start
        call    redraw
        ret
endp

; confirm card -> back to the sheet item that opened it
proc confirm_close
        mov     [mode],MODE_SHEET
        mov     eax,[sheetFocusSave]
        mov     [focus],eax
        call    redraw
        ret
endp

; cycle the value of a selector row (source / interval)
proc selector_step, item,dir
        cmp     [item],IT_SRC
        jne     .interval
        mov     eax,[wpMode]
        add     eax,[dir]
        add     eax,3
        xor     edx,edx
        mov     ecx,3
        div     ecx
        mov     [wpMode],edx
        call    config_save
        call    sheet_layout                    ; rows depend on the source; the selector stays item 0
        mov     [focus],0
        call    wallpaper_next
        cmp     [wpMode],WP_BING
        jne     .done
        call    bing_maybe_start
        jmp     .done
.interval:
        mov     eax,[wpIntIdx]
        add     eax,[dir]
        add     eax,INTERVALS
        xor     edx,edx
        mov     ecx,INTERVALS
        div     ecx
        mov     [wpIntIdx],edx
        mov     eax,[intervals+edx*4]
        mov     [wpInterval],eax
        mov     [wpSecs],0
        call    config_save
.done:  call    redraw
        ret
endp

; ---------------------------------------------------------------- animation
proc anim_start
        cmp     [animRunning],0
        jne     .ok
        mov     [animRunning],1
        invoke  GetTickCount
        mov     [animLast],eax
        invoke  SetTimer,[hwnd],TIMER_ANIM,16,0
.ok:    ret
endp

; advance v toward target by dt*1000/dur; returns eax = 1 if still moving
proc approach uses ebx, pv,target,dt,dur
        mov     ebx,[pv]
        mov     eax,[dt]
        imul    eax,1000
        xor     edx,edx
        div     [dur]
        test    eax,eax
        jnz     @f
        inc     eax
@@:     cmp     [animOn],0
        jne     @f
        mov     eax,1000                        ; animations off in Windows: jump to the end
@@:     mov     ecx,[ebx]
        mov     edx,[target]
        cmp     ecx,edx
        je      .still
        jl      .up
        sub     ecx,eax
        cmp     ecx,edx
        jg      .set
        mov     ecx,edx
        jmp     .set
.up:    add     ecx,eax
        cmp     ecx,edx
        jl      .set
        mov     ecx,edx
.set:   mov     [ebx],ecx
        xor     eax,eax
        cmp     ecx,edx
        setne   al
        ret
.still: xor     eax,eax
        ret
endp

proc anim_tick uses ebx esi edi
        invoke  GetTickCount
        mov     edi,eax
        sub     edi,[animLast]                  ; edi = dt ms
        mov     [animLast],eax
        xor     esi,esi                         ; esi = something still moving
        xor     ebx,ebx
.tiles: cmp     ebx,MAXT
        jae     .sheet
        xor     eax,eax
        cmp     [mode],MODE_HOME
        jne     @f
        cmp     ebx,[focus]
        jne     @f
        mov     eax,1000
@@:     mov     ecx,100                         ; exit 100 ms
        cmp     eax,0
        je      @f
        mov     ecx,150                         ; enter 150 ms
@@:     lea     edx,[tileProg+ebx*4]
        stdcall approach,edx,eax,edi,ecx
        or      esi,eax
        inc     ebx
        jmp     .tiles
.sheet: mov     ecx,200
        cmp     [sheetTarget],0
        jne     @f
        mov     ecx,150
@@:     stdcall approach,sheetProg,[sheetTarget],edi,ecx
        or      esi,eax
        cmp     [fading],0
        je      .done
        stdcall approach,fadeProg,1000,edi,1000
        or      esi,eax
        test    eax,eax
        jnz     .done
        call    fade_finish
.done:  call    redraw
        test    esi,esi
        jnz     .more
        mov     [animRunning],0
        invoke  KillTimer,[hwnd],TIMER_ANIM
.more:  ret
endp

proc redraw
        cmp     [hwnd],0
        je      @f
        invoke  InvalidateRect,[hwnd],0,0
@@:     ret
endp

; ---------------------------------------------------------------- periodic work (1 s)
proc sec_tick uses ebx
        inc     [secCount]
        call    shell_hide
        call    foreground_guard
        ; clock: redraw when the minute changes
        invoke  GetLocalTime,sysTime
        movzx   eax,[sysTime.wMinute]
        cmp     eax,[lastMinute]
        je      @f
        mov     [lastMinute],eax
        call    redraw
@@:     ; first start: UAC for ad blocking while we are the foreground window (else it only blinks on the hidden taskbar)
        cmp     [adLock],0
        je      @f
        dec     [adLockSecs]
        jnz     @f
        invoke  CloseHandle,[adLock]
        mov     [adLock],0
@@:     cmp     [adPending],0
        je      .wpp
        cmp     [secCount],2
        jb      .wpp
        invoke  GetForegroundWindow             ; another window in front: retry next second
        cmp     eax,[hwnd]
        jne     .wpp
        mov     [adPending],0
        call    adblock_run
.wpp:   ; deferred wallpaper change: here, not on WM_ACTIVATEAPP, which never comes when the user
        cmp     [wpPending],0                   ; returns from our own dialogs (tile editor, pickers)
        je      @f
        invoke  GetForegroundWindow
        cmp     eax,[hwnd]
        jne     @f
        mov     eax,[wpPending]
        mov     [wpPending],0
        cmp     eax,2
        je      .wpBing
        call    wallpaper_advance
        jmp     @f
.wpBing:
        stdcall wallpaper_show,bingNew
@@:     ; quick-add install finished: pick up the new program icons
        cmp     [instProc],0
        je      @f
        invoke  WaitForSingleObject,[instProc],0
        test    eax,eax                         ; WAIT_OBJECT_0
        jnz     @f
        invoke  CloseHandle,[instProc]
        mov     [instProc],0
        call    tiles_load_visuals
        call    redraw
@@:     ; network every 10 s
        mov     eax,[secCount]
        xor     edx,edx
        mov     ecx,10
        div     ecx
        test    edx,edx
        jnz     @f
        mov     ebx,[netState]
        call    net_check
        cmp     ebx,[netState]
        je      @f
        call    redraw
@@:     ; wallpaper rotation
        cmp     [wpMode],WP_FILE
        je      .bing
        cmp     [wpInterval],0                  ; 0 = rotation off: keep the current wallpaper
        je      .bing
        inc     [wpSecs]
        mov     eax,[wpInterval]
        imul    eax,60
        cmp     [wpSecs],eax
        jb      .bing
        mov     [wpSecs],0
        invoke  GetForegroundWindow
        cmp     eax,[hwnd]
        je      .now
        cmp     [wpPending],0                   ; a waiting new Bing image (2) wins over rotation
        jne     .bing
        mov     [wpPending],1                   ; change when the launcher is back on screen
        jmp     .bing
.now:   call    wallpaper_advance
.bing:  ; Bing: 5 s after start, then every 10 min (no-op once today's image is in)
        cmp     [wpMode],WP_BING
        jne     .done
        mov     eax,[secCount]
        cmp     eax,5
        je      .try
        xor     edx,edx
        mov     ecx,600
        div     ecx
        test    edx,edx
        jnz     .done
.try:   call    bing_maybe_start
.done:  ret
endp

; ---------------------------------------------------------------- resize (resolution change, TV hotplug)
proc on_resize, w,h
        mov     eax,[w]
        mov     edx,[h]
        test    eax,eax
        jz      .done
        test    edx,edx
        jz      .done
        mov     [scrW],eax
        mov     [scrH],edx
        call    metrics_free
        call    metrics_init
        call    tiles_load_visuals
        call    layout_home
        cmp     [mode],MODE_HOME
        je      @f
        call    sheet_layout
@@:     stdcall surface_free,base               ; old size: rebuild at the new one
        stdcall surface_wallpaper,base,curWall
        invoke  MoveWindow,[hwnd],0,0,[scrW],[scrH],0
        call    shell_hide
        call    redraw
.done:  ret
endp

proc app_quit
        call    shell_restore
        invoke  UnregisterHotKey,[hwnd],HOTKEY_QUIT
        invoke  DestroyWindow,[hwnd]
        ret
endp

proc crash_filter, info
        call    shell_restore                   ; never leave the user without a taskbar
        xor     eax,eax                         ; EXCEPTION_CONTINUE_SEARCH
        ret
endp

include 'render.inc'
include 'config.inc'
include 'wallpaper.inc'
include 'system.inc'
include 'editor.inc'
include 'selftest.inc'

; ================================================================ data
section '.data' data readable writeable

_wclass     du 'TVLauncherWnd',0
_title      du 'TV Launcher',0
_mutex      du 'TVLauncher.SingleInstance',0
_iniName    du 'tvlauncher.ini',0
_wallDir    du 'wallpapers',0

gdipInput   dd 1,0,0,0
pngClsid    dd 557CF406h
            dw 1A04h,11D3h
            db 9Ah,73h,00h,00h,0F8h,1Eh,0F3h,2Eh

f90         dd 90.0
f180        dd 180.0
f270        dd 270.0
f0          dd 0.0
fHalf       dd 0.5

intervals   dd 15,60,360,1440,0             ; minutes, 0 = off
INTERVALS   = 5
animOn      dd 1
focus       dd 0
mode        dd MODE_HOME
lastMinute  dd -1

; fallback tile colors (top) - the bottom of the gradient is 75 % of it
tileColors  dd 0FFE11D48h,0FF2563EBh,0FF16A34Ah,0FFCA8A04h,0FF7C3AEDh,0FF0891B2h,0FFDB2777h,0FFEA580Ch

; Ukrainian UI strings
s_settings  du 'Налаштування',0
s_gWall     du 'ФОН',0
s_gTiles    du 'ПЛИТКИ',0
s_gSystem   du 'СИСТЕМА',0
s_gPower    du 'ЖИВЛЕННЯ',0
s_src       du 'Джерело',0
s_pickFile  du 'Вибрати файл…',0
s_pickDir   du 'Вибрати папку…',0
s_interval  du 'Інтервал',0
s_next      du 'Наступна шпалера',0
s_tiles     du 'Редагувати плитки…',0
s_auto      du 'Автозапуск',0
s_config    du 'Відкрити config',0
s_exit      du 'Вийти з лаунчера',0
s_sleep     du 'Сон',0
s_adblock   du 'Блокування реклами',0
s_update    du 'Оновити лаунчер',0
s_adOn      du 'увімкнено',0
s_adOff     du 'вимкнено',0
s_fmtVer    du 'v%s',0
s_key       du 'Кнопка закриття',0
s_keyPress  du 'Натисніть кнопку…',0
s_fmtKey    du 'Код %d',0
keyNames    dd 0A6h,kBack, 1Bh,kEsc, 08h,kBksp, 0ACh,kHome, 24h,kHome2, 5Dh,kMenu, 0
kBack       du 'Back',0
kEsc        du 'Esc',0
kBksp       du 'Backspace',0
kHome       du 'Home (браузер)',0
kHome2      du 'Home',0
kMenu       du 'Menu',0
s_reboot    du 'Перезав.',0
s_off       du 'Вимкнути',0
s_qReboot   du 'Перезавантажити комп',27h,'ютер?',0
s_qOff      du 'Вимкнути комп',27h,'ютер?',0
s_no        du 'Ні',0
s_yes       du 'Так',0
s_srcNames  dd s_srcFile,s_srcFolder,s_srcBing
s_srcFile   du 'Файл',0
s_srcFolder du 'Папка',0
s_srcBing   du 'Bing',0
s_intNames  dd s_i15,s_i60,s_i360,s_i1440,s_iOff
s_i15       du '15 хв',0
s_i60       du '1 год',0
s_i360      du '6 год',0
s_i1440     du 'щодня',0
s_iOff      du 'вимкнено',0
s_launchErr du 'Не вдалося запустити:',13,10,0
s_fmtSel    du '‹  %s  ›',0
g_net       du 0E701h,0                     ; Segoe MDL2 Assets glyphs: Wi-Fi
g_wired     du 0E839h,0                     ; wired (same as the Windows taskbar)
g_offline   du 0F384h,0                     ; no network
g_gear      du 0E713h,0

_argSheet   du '/sheet',0
_argShot    du '/shot ',0
_argSelf    du '/selftest',0
_argFetch   du '/fetch ',0
stFails     dd 0
stJson      db '{"images":[{"startdate":"20261210","url":"/th?x","urlbase":"/th?id=OHR.Deer_ROW1","t":1}]}',0
stJsonLen   = $ - stJson
stUrlbase   db '/th?id=OHR.Deer_ROW1',0
stMissing   db '"nope":"',0
stBadDate   db '2026..10',0
stJpgUpper  du 'photo.JPG',0
stTxt       du 'notes.txt',0
stPath      du 'C:\a\Moonlight.exe',0
stExe       du 'Moonlight.exe',0
stIni       du 'tvl-selftest.ini',0
stQuoted    du '"D:\My film.mkv"',0
_fmtTile    du 'Tile%d',0
_fmtD       du '%d',0
_fmtQuoted  du '"%s"',0
bom         db 0FFh,0FEh
_sGeneral   du 'General',0
_sWall      du 'Wallpaper',0
_kCount     du 'Count',0
_kCloseKey  du 'CloseKey',0
_kName      du 'Name',0
_kCommand   du 'Command',0
_kArgs      du 'Args',0
_kIcon      du 'Icon',0
_kMode      du 'Mode',0
_kFile      du 'File',0
_kFolder    du 'Folder',0
_kInterval  du 'Interval',0
_kLastBing  du 'LastBing',0
modeNames   dd _mFile,_mFolder,_mBing
_mFile      du 'file',0
_mFolder    du 'folder',0
_mBing      du 'bing',0
_empty      du 0
_quote      du '"',0
_notepad    du 'notepad.exe',0
_scheme     du '://',0
_backslash  du '\',0
_starAll    du '\*',0
_appPaths   du 'SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\',0
_eJpg       du '.jpg',0
_eJpeg      du '.jpeg',0
_ePng       du '.png',0
_eBmp       du '.bmp',0
_filterImg  du 'Зображення',0,'*.jpg;*.jpeg;*.png;*.bmp;*.ico',0,'Усі файли',0,'*.*',0,0
_filterExe  du 'Програми',0,'*.exe;*.lnk;*.bat;*.cmd',0,'Усі файли',0,'*.*',0,0
_agent      du 'TVLauncher',0
_bingApiFmt du 'https://www.bing.com/HPImageArchive.aspx?format=js&idx=%d&n=1',0
_kCurrent   du 'Current',0
_bingHost   du 'https://www.bing.com',0
_bingSize   du '_1920x1080.jpg',0
_part       du '.part',0
_fmtBingFile du '%s\%d.jpg',0
_jStart     db '"startdate":"',0
_jUrlbase   db '"urlbase":"',0
_trayMain   du 'Shell_TrayWnd',0
_traySecond du 'Shell_SecondaryTrayWnd',0
_progman    du 'Progman',0
_workerw    du 'WorkerW',0
_runKey     du 'Software\Microsoft\Windows\CurrentVersion\Run',0
_runName    du 'TVLauncher',0
_shutdownPriv du 'SeShutdownPrivilege',0
s_newTile   du 'Нова плитка',0
; quick-add apps (editor buttons) = the default tiles on first start
; QA_SIZE record: name, command (also the presence check), args template (%s = exe dir), winget id,
;                 icon (made by install.ps1), extra install.ps1 switches
QA_COUNT    = 5
quickApps   dd qnNetflix,qcEdge,qaNetflix,qiEdge,qpNetflix,_empty
            dd qnExFs,qcChrome,qaExFs,qiChrome,qpExFs,_empty
            dd qnYouTube,qcChrome,qaYouTube,qiChrome,qpYouTube,_empty
            dd qnChrome,qcChrome,qaChrome,qiChrome,qpChrome,_empty
            dd qnMoon,qcMoon,_empty,qiMoon,_empty,_moonFull
qnNetflix   du 'Netflix',0
qnExFs      du 'Ex-Fs',0
qnYouTube   du 'YouTube',0
qnChrome    du 'Chrome',0
qnMoon      du 'Moonlight',0
qcEdge      du 'msedge.exe',0
qcChrome    du 'chrome.exe',0
qcMoon      du 'C:\Program Files\Moonlight Game Streaming\Moonlight.exe',0
; web apps get their own browser profile: a running browser ignores --start-fullscreen / --user-agent of a new window
; Netflix: same Edge engine + PlayReady DRM as the Store "app" (which is only an Edge PWA), but fullscreen works
qaNetflix   du '--user-data-dir="%sedge-tv" --no-first-run --app=https://www.netflix.com/browse --start-fullscreen',0
; Ex-Fs: scale 1.6 = its 1200 px desktop column across 1920, and screen height / 1.6 < 768 switches the site to its
; full-width phone layout (player right under the title). shortcut: fixed for 1080-1200 px tall screens, compute from scrH for 4K
qaExFs      du '--user-data-dir="%schrome-app" --no-first-run --disable-features=Translate --force-device-scale-factor=1.6 --app=https://ex-fs.net/ --start-fullscreen',0
; TV user agent, else /tv redirects to desktop YouTube
qaYouTube   du '--user-data-dir="%schrome-tv" --no-first-run --app=https://www.youtube.com/tv --start-fullscreen '
            du '--user-agent="Mozilla/5.0 (SMART-TV; LINUX; Tizen 6.0) AppleWebKit/537.36 (KHTML, like Gecko) 85.0.4183.93/6.0 TV Safari/537.36"',0
qaChrome    du '--start-fullscreen',0
qiEdge      du 'Microsoft.Edge',0
qiChrome    du 'Google.Chrome',0
qiMoon      du 'MoonlightGameStreamingProject.Moonlight',0
qpNetflix   du 'icons\netflix.png',0
qpExFs      du 'icons\exfs.png',0
qpYouTube   du 'icons\youtube.png',0
qpChrome    du 'icons\chrome.png',0
_instPs1    du 'tvl-install.ps1',0
_instFmt    du '"%s" -NoProfile -ExecutionPolicy Bypass -File "%s" -Dir "%sicons" %s',0
_instId     du ' -Id ',0
_moonFull   du '-Moonlight',0            ; Moonlight UI fullscreen (also the first-start switch)
_runas      du 'runas',0
_psRel      du '\WindowsPowerShell\v1.0\powershell.exe',0
_adFmt      du '-NoProfile -ExecutionPolicy Bypass -File "%s" -Adblock',0   ; elevated: uBOL + hosts + browser policies
_updFmt     du '-Update %s -Owner %u',0
_ubolKey    du 'SOFTWARE\Policies\Google\Chrome\3rdparty\extensions\ddkjiahejlhfcafbddmgiahcphecmpfh\policy',0
appVer      du '1.1.3',0                 ; = GitHub release tag v1.1.3; the updater compares the two
instScript  file 'install.ps1'                  ; UTF-8 with BOM (PowerShell 5.1 reads Cyrillic only with it)
INST_SIZE   = $ - instScript

fnUI        du 'Segoe UI',0
fnSemi      du 'Segoe UI Semibold',0
fnIcons     du 'Segoe MDL2 Assets',0

align 4
; ---- uninitialised
hInst       dd ?
hwnd        dd ?
hCursor     dd ?
gdipToken   dd ?
scrW        dd ?
scrH        dd ?
rndSeed     dd ?
shotMode    dd ?
shotSheet   dd ?
selfTest    dd ?
fetchIdx    dd ?
bingNextReq dd ?
secCount    dd ?
animRunning dd ?
animLast    dd ?
sheetProg   dd ?
sheetTarget dd ?
sheetFocusSave dd ?
confirmItem dd ?
fading      dd ?
fadeProg    dd ?
wpPending   dd ?
wpSecs      dd ?
netState    dd ?
autoOn      dd ?
tmpImg      dd ?
tmpF        dd ?
tmpF2       dd ?
rcf          dd 4 dup ?                      ; RectF for text
rcf2         dd 4 dup ?
pts         dd 16 dup ?                     ; POINT list (gradients, polygons)

wc          WNDCLASSEX
msg         MSG
ps          PAINTSTRUCT
sysTime     SYSTEMTIME
gearRect    RECT
btnNoRect   RECT
btnYesRect  RECT
cardRect    RECT
mouseDown   dd ?
closeKey    dd ?
keyLearn    dd ?
backDown    dd ?
backFired   dd ?
backWnd     dd ?
backScan    dd ?
backExt     dd ?
replayLeft  dd ?
backTimer   dd ?
hkHook      dd ?
rehookTimer dd ?
hkMsg       MSG
keyName     rw 32
hookBuf     rw MAX_PATH
lastMouse   dd ?

; tiles
tileCount   dd ?
tiles       rb TD_SIZE*MAXT
tImg        dd MAXT dup ?                   ; GpImage: custom picture or icon bitmap
tIsPic      dd MAXT dup ?
tTex        dd MAXT dup ?                   ; texture brush for pictures
tBuf        dd MAXT dup ?                   ; pixel memory behind an icon bitmap
tIW         dd MAXT dup ?
tIH         dd MAXT dup ?
tileProg    dd MAXT dup ?
tileX       dd MAXT dup ?
tileY       dd MAXT dup ?

; settings sheet layout
itemCount   dd ?
items       dd MAXITEMS dup ?
itX         dd MAXITEMS dup ?
itY         dd MAXITEMS dup ?
itW         dd MAXITEMS dup ?
itH         dd MAXITEMS dup ?
itHdr       dd MAXITEMS dup ?               ; header y above the item, 0 = none

include 'vars.inc'

; ================================================================ imports
section '.idata' import data readable writeable

  library kernel32,'KERNEL32.DLL', user32,'USER32.DLL', gdi32,'GDI32.DLL', advapi32,'ADVAPI32.DLL', \
          shell32,'SHELL32.DLL', comdlg32,'COMDLG32.DLL', ole32,'OLE32.DLL', gdiplus,'GDIPLUS.DLL', \
          msimg32,'MSIMG32.DLL', wininet,'WININET.DLL', iphlpapi,'IPHLPAPI.DLL', powrprof,'POWRPROF.DLL', \
          user32x,'USER32.DLL', advapi32x,'ADVAPI32.DLL', kernel32x,'KERNEL32.DLL'

  include 'api\kernel32.inc'
  include 'api\user32.inc'
  include 'api\gdi32.inc'
  include 'api\advapi32.inc'
  include 'api\shell32.inc'
  include 'api\comdlg32.inc'

  import user32x, PrivateExtractIconsW,'PrivateExtractIconsW', AllowSetForegroundWindow,'AllowSetForegroundWindow'
  import advapi32x, RegGetValueW,'RegGetValueW'
  import kernel32x, QueryFullProcessImageNameW,'QueryFullProcessImageNameW'
  import ole32, CoInitializeEx,'CoInitializeEx', CoTaskMemFree,'CoTaskMemFree'
  import msimg32, AlphaBlend,'AlphaBlend'
  import iphlpapi, GetAdaptersInfo,'GetAdaptersInfo'
  import powrprof, SetSuspendState,'SetSuspendState'
  import wininet, InternetOpenW,'InternetOpenW', InternetOpenUrlW,'InternetOpenUrlW', \
         InternetReadFile,'InternetReadFile', InternetCloseHandle,'InternetCloseHandle'
  import gdiplus, \
         GdiplusStartup,'GdiplusStartup', GdiplusShutdown,'GdiplusShutdown', \
         GdipCreateFromHDC,'GdipCreateFromHDC', GdipDeleteGraphics,'GdipDeleteGraphics', \
         GdipSetSmoothingMode,'GdipSetSmoothingMode', GdipSetTextRenderingHint,'GdipSetTextRenderingHint', \
         GdipSetInterpolationMode,'GdipSetInterpolationMode', GdipGraphicsClear,'GdipGraphicsClear', \
         GdipCreatePath,'GdipCreatePath', GdipDeletePath,'GdipDeletePath', GdipResetPath,'GdipResetPath', \
         GdipAddPathArcI,'GdipAddPathArcI', GdipClosePathFigure,'GdipClosePathFigure', \
         GdipFillPath,'GdipFillPath', GdipDrawPath,'GdipDrawPath', \
         GdipCreateSolidFill,'GdipCreateSolidFill', GdipSetSolidFillColor,'GdipSetSolidFillColor', \
         GdipDeleteBrush,'GdipDeleteBrush', GdipCreatePen1,'GdipCreatePen1', GdipDeletePen,'GdipDeletePen', \
         GdipSetPenLineJoin,'GdipSetPenLineJoin', GdipCreateLineBrushI,'GdipCreateLineBrushI', \
         GdipFillRectangleI,'GdipFillRectangleI', GdipFillEllipseI,'GdipFillEllipseI', \
         GdipDrawEllipseI,'GdipDrawEllipseI', GdipFillPolygonI,'GdipFillPolygonI', GdipDrawPolygonI,'GdipDrawPolygonI', \
         GdipLoadImageFromFile,'GdipLoadImageFromFile', GdipDisposeImage,'GdipDisposeImage', \
         GdipGetImageWidth,'GdipGetImageWidth', GdipGetImageHeight,'GdipGetImageHeight', \
         GdipDrawImageRectI,'GdipDrawImageRectI', GdipDrawImageRectRectI,'GdipDrawImageRectRectI', \
         GdipCreateTexture,'GdipCreateTexture', GdipResetTextureTransform,'GdipResetTextureTransform', \
         GdipScaleTextureTransform,'GdipScaleTextureTransform', GdipTranslateTextureTransform,'GdipTranslateTextureTransform', \
         GdipCreateFontFamilyFromName,'GdipCreateFontFamilyFromName', GdipDeleteFontFamily,'GdipDeleteFontFamily', \
         GdipCreateFont,'GdipCreateFont', GdipDeleteFont,'GdipDeleteFont', \
         GdipCreateStringFormat,'GdipCreateStringFormat', GdipDeleteStringFormat,'GdipDeleteStringFormat', GdipSetStringFormatAlign,'GdipSetStringFormatAlign', \
         GdipSetStringFormatLineAlign,'GdipSetStringFormatLineAlign', \
         GdipDrawString,'GdipDrawString', GdipAddPathString,'GdipAddPathString', GdipGetPathWorldBounds,'GdipGetPathWorldBounds', GdipMeasureString,'GdipMeasureString', \
         GdipCreateBitmapFromScan0,'GdipCreateBitmapFromScan0', GdipCreateBitmapFromHBITMAP,'GdipCreateBitmapFromHBITMAP', \
         GdipGetImageGraphicsContext,'GdipGetImageGraphicsContext', GdipCreateHICONFromBitmap,'GdipCreateHICONFromBitmap', \
         GdipSaveImageToFile,'GdipSaveImageToFile'

; ================================================================ resources
section '.rsrc' resource data readable

  directory RT_ICON,icons, RT_GROUP_ICON,group_icons, RT_DIALOG,dialogs, 24,manifests

  resource icons, 1,LANG_NEUTRAL,icon16, 2,LANG_NEUTRAL,icon32, 3,LANG_NEUTRAL,icon48, 4,LANG_NEUTRAL,icon256
  resource group_icons, 1,LANG_NEUTRAL,main_icon
  resource dialogs, 100,LANG_NEUTRAL,dlg_tiles
  resource manifests, 1,LANG_NEUTRAL,manifest

  include 'editor_dlg.inc'

  ; generated by tools\make_icon.ps1
  icon main_icon, icon16,'../res/icon16.ico', icon32,'../res/icon32.ico', icon48,'../res/icon48.ico', icon256,'../res/icon256.ico'

  resdata manifest
    db '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
    db '<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">'
    db '<application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings>'
    db '<dpiAware xmlns="http://schemas.microsoft.com/SMI/2005/WindowsSettings">true/pm</dpiAware>'
    db '<dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness>'
    db '</windowsSettings></application>'
    db '<dependency><dependentAssembly><assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" '
    db 'version="6.0.0.0" processorArchitecture="*" publicKeyToken="6595b64144ccf1df" language="*"/>'
    db '</dependentAssembly></dependency>'
    db '<compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application>'
    db '<supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility>'
    db '</assembly>'
  endres
