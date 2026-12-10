; ---------------------------------------------------------------- tile editor (standard Win32 dialog)

IDC_LIST    = 101
IDC_ADD     = 102
IDC_DEL     = 103
IDC_UP      = 104
IDC_DOWN    = 105
IDC_NAME    = 201
IDC_CMD     = 202
IDC_ARGS    = 203
IDC_ICON    = 204
IDC_BRCMD   = 211
IDC_BRICON  = 212
IDC_Q1      = 221                               ; quick-add buttons, IDC_Q1 + index into quickApps
IDC_Q2      = 222
IDC_Q3      = 223
IDC_Q4      = 224
IDC_Q5      = 225

proc editor_open, sel
        invoke  DialogBoxParam,[hInst],100,[hwnd],EditorProc,[sel]
        test    eax,eax
        jz      .done
        call    config_save
        call    tiles_load_visuals
        call    layout_home
        mov     eax,[tileCount]
        cmp     [mode],MODE_HOME
        jne     .done
        cmp     [focus],eax
        jbe     .done
        mov     [focus],eax
.done:  call    redraw
        ret
endp

; edTiles is the working copy; tiles[] is only touched on OK
proc EditorProc uses ebx esi edi, hdlg,umsg,wparam,lparam
        mov     eax,[umsg]
        cmp     eax,WM_INITDIALOG
        je      .init
        cmp     eax,WM_COMMAND
        je      .command
        cmp     eax,WM_CLOSE
        je      .cancel
        xor     eax,eax
        ret

.init:  mov     eax,[hdlg]
        mov     [edDlg],eax
        mov     esi,tiles
        mov     edi,edTiles
        mov     ecx,TD_SIZE*MAXT/4
        rep     movsd
        mov     eax,[tileCount]
        mov     [edCount],eax
        mov     eax,[lparam]
        cmp     eax,[edCount]
        jb      @f
        xor     eax,eax
@@:     mov     [edSel],eax
        invoke  SendDlgItemMessage,[hdlg],IDC_NAME,EM_LIMITTEXT,NAME_LEN-1,0
        invoke  SendDlgItemMessage,[hdlg],IDC_CMD,EM_LIMITTEXT,CMD_LEN-1,0
        invoke  SendDlgItemMessage,[hdlg],IDC_ARGS,EM_LIMITTEXT,ARGS_LEN-1,0
        invoke  SendDlgItemMessage,[hdlg],IDC_ICON,EM_LIMITTEXT,ICON_LEN-1,0
        call    ed_fill_list
        call    ed_load
        mov     eax,1
        ret

.command:
        movzx   ebx,word [wparam]               ; id
        movzx   esi,word [wparam+2]             ; notification
        cmp     ebx,IDOK
        je      .ok
        cmp     ebx,IDCANCEL
        je      .cancel
        cmp     ebx,IDC_LIST
        je      .list
        cmp     ebx,IDC_NAME
        je      .name
        cmp     ebx,IDC_ADD
        je      .add
        cmp     ebx,IDC_DEL
        je      .del
        cmp     ebx,IDC_UP
        je      .up
        cmp     ebx,IDC_DOWN
        je      .down
        cmp     ebx,IDC_BRCMD
        je      .brcmd
        cmp     ebx,IDC_BRICON
        je      .bricon
        sub     ebx,IDC_Q1
        cmp     ebx,IDC_Q5-IDC_Q1
        ja      .ret0
        stdcall ed_quick,ebx
        jmp     .ret0

.list:  cmp     esi,LBN_SELCHANGE
        jne     .ret0
        call    ed_save
        invoke  SendDlgItemMessage,[hdlg],IDC_LIST,LB_GETCURSEL,0,0
        cmp     eax,-1
        je      .ret0
        mov     [edSel],eax
        call    ed_load
        jmp     .ret0

.name:  cmp     esi,EN_CHANGE                   ; live rename in the list
        jne     .ret0
        cmp     [edLoading],0
        jne     .ret0
        call    ed_save
        call    ed_fill_list
        jmp     .ret0

.add:   cmp     [edCount],MAXT
        jae     .ret0
        call    ed_save
        mov     eax,[edCount]
        imul    edi,eax,TD_SIZE
        add     edi,edTiles
        push    edi
        xor     eax,eax
        mov     ecx,TD_SIZE/4
        rep     stosd
        pop     edi
        invoke  lstrcpy,edi,s_newTile
        mov     eax,[edCount]
        mov     [edSel],eax
        inc     [edCount]
        call    ed_fill_list
        call    ed_load
        jmp     .ret0

.del:   cmp     [edCount],1
        jbe     .ret0
        imul    edi,[edSel],TD_SIZE
        add     edi,edTiles
        lea     esi,[edi+TD_SIZE]
        mov     ecx,edTiles+TD_SIZE*MAXT
        sub     ecx,esi
        shr     ecx,2
        rep     movsd
        dec     [edCount]
        mov     eax,[edCount]
        cmp     [edSel],eax
        jb      @f
        dec     eax
        mov     [edSel],eax
@@:     call    ed_fill_list
        call    ed_load
        jmp     .ret0

.up:    cmp     [edSel],0
        je      .ret0
        call    ed_save
        mov     eax,[edSel]
        dec     eax
        stdcall ed_swap,eax
        dec     [edSel]
        call    ed_fill_list
        jmp     .ret0

.down:  mov     eax,[edSel]
        inc     eax
        cmp     eax,[edCount]
        jae     .ret0
        call    ed_save
        stdcall ed_swap,[edSel]
        inc     [edSel]
        call    ed_fill_list
        jmp     .ret0

.brcmd: stdcall ed_browse,IDC_CMD,_filterExe
        jmp     .ret0
.bricon:
        stdcall ed_browse,IDC_ICON,_filterImg
        jmp     .ret0

.ok:    call    ed_save
        mov     esi,edTiles
        mov     edi,tiles
        mov     ecx,TD_SIZE*MAXT/4
        rep     movsd
        mov     eax,[edCount]
        mov     [tileCount],eax
        invoke  EndDialog,[hdlg],1
        jmp     .ret1
.cancel:
        invoke  EndDialog,[hdlg],0
.ret1:  mov     eax,1
        ret
.ret0:  xor     eax,eax
        ret
endp

proc ed_rec                                     ; eax -> selected record
        imul    eax,[edSel],TD_SIZE
        add     eax,edTiles
        ret
endp

proc ed_fill_list uses ebx
        invoke  SendDlgItemMessage,[edDlg],IDC_LIST,LB_RESETCONTENT,0,0
        xor     ebx,ebx
.l:     cmp     ebx,[edCount]
        jae     .sel
        imul    eax,ebx,TD_SIZE
        add     eax,edTiles
        invoke  SendDlgItemMessage,[edDlg],IDC_LIST,LB_ADDSTRING,0,eax
        inc     ebx
        jmp     .l
.sel:   invoke  SendDlgItemMessage,[edDlg],IDC_LIST,LB_SETCURSEL,[edSel],0
        ret
endp

proc ed_load uses ebx
        mov     [edLoading],1
        call    ed_rec
        mov     ebx,eax
        irps f, NAME CMD ARGS ICON {
          lea    eax,[ebx+TD_#f]
          invoke SetDlgItemText,[edDlg],IDC_#f,eax
        }
        mov     [edLoading],0
        ret
endp

proc ed_save uses ebx
        call    ed_rec
        mov     ebx,eax
        irps f, NAME CMD ARGS ICON {
          lea    eax,[ebx+TD_#f]
          invoke GetDlgItemText,[edDlg],IDC_#f,eax,f#_LEN
        }
        cmp     word [ebx+TD_NAME],0
        jne     @f
        mov     dword [ebx+TD_NAME],'?'
@@:     ret
endp

proc ed_swap uses esi edi, a                    ; swap records a and a+1
        imul    esi,[a],TD_SIZE
        add     esi,edTiles
        lea     edi,[esi+TD_SIZE]
        mov     ecx,TD_SIZE/4
.s:     mov     eax,[esi]
        mov     edx,[edi]
        mov     [esi],edx
        mov     [edi],eax
        add     esi,4
        add     edi,4
        loop    .s
        ret
endp

proc ed_browse, id,filter
        invoke  GetDlgItemText,[edDlg],[id],pathBuf,MAX_PATH
        mov     [ofn.lStructSize],sizeof.OPENFILENAME
        mov     eax,[edDlg]
        mov     [ofn.hwndOwner],eax
        mov     eax,[filter]
        mov     [ofn.lpstrFilter],eax
        mov     [ofn.lpstrFile],pathBuf
        mov     [ofn.nMaxFile],MAX_PATH
        mov     [ofn.Flags],OFN_FILEMUSTEXIST+OFN_HIDEREADONLY+OFN_NOCHANGEDIR
        invoke  GetOpenFileName,ofn
        test    eax,eax
        jnz     .set
        invoke  CommDlgExtendedError            ; field held a URL or shell: path (not a file name): open empty
        cmp     eax,3002h                       ; FNERR_INVALIDFILENAME
        jne     .done
        mov     word [pathBuf],0
        invoke  GetOpenFileName,ofn
        test    eax,eax
        jz      .done
.set:   invoke  SetDlgItemText,[edDlg],[id],pathBuf
.done:  ret
endp

; quick add: tile q of quickApps (replaces a tile with the same name, else appends), then make sure the app is there
QA_SIZE = 24                                    ; name, command, args template (%s = exeDir), winget id, icon, script switches
proc ed_quick uses ebx esi edi, q
        call    ed_save
        imul    esi,[q],QA_SIZE
        add     esi,quickApps
        xor     ebx,ebx
.find:  cmp     ebx,[edCount]
        jae     .new
        imul    edi,ebx,TD_SIZE
        add     edi,edTiles
        invoke  lstrcmpi,edi,dword [esi]        ; TD_NAME = 0
        test    eax,eax
        jz      .fill
        inc     ebx
        jmp     .find
.new:   cmp     ebx,MAXT
        jae     .ensure                         ; no room: still install, the user can edit a tile by hand
        inc     [edCount]
        imul    edi,ebx,TD_SIZE
        add     edi,edTiles
.fill:  mov     [edSel],ebx
        stdcall quick_fill,edi,esi
        call    ed_fill_list
        call    ed_load
.ensure:
        stdcall app_ensure,esi
        ret
endp

; tile record dst = quickApps record qa
proc quick_fill uses esi edi, dst,qa
        mov     edi,[dst]
        mov     esi,[qa]
        invoke  lstrcpyn,edi,dword [esi],NAME_LEN
        lea     eax,[edi+TD_CMD]
        invoke  lstrcpyn,eax,dword [esi+4],CMD_LEN
        cinvoke wsprintf,pathBuf2,dword [esi+8],exeDir
        lea     eax,[edi+TD_ARGS]
        invoke  lstrcpyn,eax,pathBuf2,ARGS_LEN
        lea     eax,[edi+TD_ICON]
        invoke  lstrcpyn,eax,dword [esi+16],ICON_LEN
        ret
endp

; tile command missing (bare exe name -> App Paths, or a full path) -> install in a visible console,
; else just the icons and switches (hidden)
proc app_ensure uses esi, qa
        mov     esi,[qa]
        stdcall resolve_exe,dword [esi+4]
        test    eax,eax
        jz      .install
        invoke  GetFileAttributes,pathBuf
        cmp     eax,-1
        je      .install
        stdcall run_script,dword [esi+20],SW_HIDE
        ret
.install:
        invoke  lstrcpy,selBuf,dword [esi+20]
        invoke  lstrcat,selBuf,_instId
        invoke  lstrcat,selBuf,dword [esi+12]
        stdcall run_script,selBuf,SW_SHOWNORMAL
        ret
endp

; embedded install.ps1 -> %TEMP%\tvl-install.ps1 (path in pathBuf); eax = 0 on failure
proc script_write uses ebx
        invoke  GetTempPath,MAX_PATH,pathBuf
        invoke  lstrcat,pathBuf,_instPs1
        invoke  CreateFile,pathBuf,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0
        cmp     eax,-1
        je      .fail
        mov     ebx,eax
        invoke  WriteFile,ebx,instScript,INST_SIZE,numBuf,0
        invoke  CloseHandle,ebx
        mov     eax,1
        ret
.fail:  xor     eax,eax
        ret
endp

; ad blocking + browser policies need admin. The launcher asks for UAC itself while it is in the foreground:
; a hidden background script only gets a blinking taskbar button, and the taskbar is hidden
proc adblock_run
        cmp     [adLock],0                      ; pressed again within 30 s: drop the old lock first
        je      @f
        invoke  CloseHandle,[adLock]
        mov     [adLock],0
@@:     call    script_write
        test    eax,eax
        jz      .done
        ; read-only share lock: no same-user process can swap the script while UAC waits and PowerShell reads it;
        ; sec_tick drops the lock after 30 s (run_script cannot rewrite the file until then)
        invoke  CreateFile,pathBuf,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0
        cmp     eax,-1
        je      .done
        mov     [adLock],eax
        mov     [adLockSecs],30
        cinvoke wsprintf,pathBuf2,_adFmt,pathBuf
        invoke  ShellExecute,[hwnd],_runas,psExe,pathBuf2,0,SW_SHOWNORMAL
.done:  ret
endp

; check GitHub for a newer release; the script closes us, swaps the exe and starts the new one
proc update_run
        invoke  GetCurrentProcessId
        cinvoke wsprintf,selBuf,_updFmt,appVer,eax
        stdcall run_script,selBuf,SW_SHOWNORMAL
        ret
endp

; 1 when the uBlock Origin Lite admin policy is in place
proc adblock_state
        locals
          hk dd ?
        endl
        lea     eax,[hk]
        invoke  RegOpenKeyEx,HKEY_LOCAL_MACHINE,_ubolKey,0,KEY_QUERY_VALUE,eax
        test    eax,eax
        jnz     .no
        invoke  RegCloseKey,[hk]
        mov     eax,1
        ret
.no:    xor     eax,eax
        ret
endp

; write the embedded install.ps1 to %TEMP% and run it: icons into exeDir\icons, plus "extra" (e.g. -Id X)
proc run_script uses ebx, extra,show
        call    script_write
        test    eax,eax
        jz      .done
        cinvoke wsprintf,pathBuf2,_instFmt,psExe,pathBuf,exeDir,[extra]
        mov     [stInfo.cb],sizeof.STARTUPINFO
        mov     [stInfo.dwFlags],STARTF_USESHOWWINDOW
        mov     eax,[show]
        mov     [stInfo.wShowWindow],ax
        invoke  CreateProcess,0,pathBuf2,0,0,0,CREATE_NEW_CONSOLE,0,0,stInfo,prInfo
        test    eax,eax
        jz      .done
        invoke  CloseHandle,[prInfo.hThread]
        cmp     [instProc],0                    ; watch only the latest run (sec_tick reloads icons)
        je      @f
        invoke  CloseHandle,[instProc]
@@:     mov     eax,[prInfo.hProcess]
        mov     [instProc],eax
.done:  ret
endp
