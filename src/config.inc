; ---------------------------------------------------------------- paths, command line, INI config, tiles

proc init_paths uses edi
        ; full path: a bare "powershell.exe" is searched in the exe folder first, and that one may run elevated
        invoke  GetSystemDirectory,psExe,MAX_PATH
        invoke  lstrcat,psExe,_psRel
        invoke  GetModuleFileName,0,exeDir,MAX_PATH
        lea     edi,[exeDir+eax*2]
.back:  cmp     edi,exeDir
        jbe     .cut
        cmp     word [edi-2],'\'
        je      .cut
        sub     edi,2
        jmp     .back
.cut:   mov     word [edi],0                    ; exeDir keeps the trailing backslash
        invoke  lstrcpy,iniPath,exeDir
        invoke  lstrcat,iniPath,_iniName
        invoke  lstrcpy,wallDir,exeDir
        invoke  lstrcat,wallDir,_wallDir
        ret
endp

; "/shot <file.png>" and "/sheet" (self-check mode)
proc parse_cmdline uses esi edi
        invoke  GetCommandLine
        mov     esi,eax
        stdcall wfind,esi,_argSelf
        test    eax,eax
        jz      @f
        mov     [selfTest],1
@@:     stdcall wfind,esi,_argFetch
        test    eax,eax
        jz      @f
        movzx   eax,word [eax+14]               ; one digit after "/fetch "
        sub     eax,'0'
        cmp     eax,8
        ja      @f
        mov     [fetchIdx],eax
@@:
        stdcall wfind,esi,_argSheet
        test    eax,eax
        jz      @f
        mov     [shotSheet],1
@@:     stdcall wfind,esi,_argShot
        test    eax,eax
        jz      .done
        mov     [shotMode],1
        lea     esi,[eax+12]                    ; past "/shot "
        mov     edi,shotPath
.c:     lodsw
        cmp     ax,' '
        je      .fin
        cmp     ax,0
        je      .fin
        stosw
        jmp     .c
.fin:   xor     eax,eax
        stosw
.done:  ret
endp

; eax -> first occurrence of needle in hay (wide), or 0
proc wfind uses esi edi, hay,needle
        mov     edx,[hay]
.outer: cmp     word [edx],0
        je      .no
        mov     esi,edx
        mov     edi,[needle]
.inner: mov     ax,[edi]
        test    ax,ax
        jz      .yes
        cmp     ax,[esi]
        jne     .adv
        add     esi,2
        add     edi,2
        jmp     .inner
.adv:   add     edx,2
        jmp     .outer
.yes:   mov     eax,edx
        ret
.no:    xor     eax,eax
        ret
endp

; eax -> tile text record i
proc tile_ptr, i
        imul    eax,[i],TD_SIZE
        add     eax,tiles
        ret
endp

proc tile_section, i                            ; sectBuf = "TileN" (1-based)
        mov     eax,[i]
        inc     eax
        cinvoke wsprintf,sectBuf,_fmtTile,eax
        ret
endp

proc config_load uses ebx esi edi
        invoke  GetFileAttributes,iniPath
        cmp     eax,-1
        jne     .read
        ; first start: UTF-16 file with BOM (so Get/WritePrivateProfileStringW keep Cyrillic), then defaults
        invoke  CreateFile,iniPath,GENERIC_WRITE,0,0,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,0
        cmp     eax,-1
        je      .defaults
        mov     ebx,eax
        invoke  WriteFile,ebx,bom,2,numBuf,0
        invoke  CloseHandle,ebx
.defaults:
        mov     [tileCount],QA_COUNT
        mov     [closeKey],VK_BACK_DEF
        xor     ebx,ebx
.d:     stdcall tile_ptr,ebx
        imul    esi,ebx,QA_SIZE
        add     esi,quickApps
        stdcall quick_fill,eax,esi
        inc     ebx
        cmp     ebx,QA_COUNT
        jb      .d
        cmp     [shotMode],0                    ; tile pictures for the defaults (hidden; sec_tick reloads them)
        jne     @f
        invoke  GetFileAttributes,iniPath       ; folder not writable (Program Files): no INI, so skip the first-run
        cmp     eax,-1                          ; work, else UAC and the icon script repeat on every boot
        je      @f
        stdcall run_script,_moonFull,SW_HIDE    ; defaults include Moonlight
        mov     [adPending],1                   ; ... and Chrome web apps: sec_tick asks for UAC
@@:
        mov     [wpMode],WP_BING
        mov     [wpInterval],60
        mov     [wpIntIdx],1
        mov     word [wpFile],0
        mov     word [wpFolder],0
        call    config_save
        ret

.read:  invoke  GetPrivateProfileInt,_sGeneral,_kCount,4,iniPath
        cmp     eax,1
        jge     @f
        mov     eax,1
@@:     cmp     eax,MAXT
        jle     @f
        mov     eax,MAXT
@@:     mov     [tileCount],eax
        invoke  GetPrivateProfileInt,_sGeneral,_kCloseKey,VK_BACK_DEF,iniPath
        mov     [closeKey],eax
        xor     ebx,ebx
.t:     cmp     ebx,[tileCount]
        jae     .wall
        stdcall tile_section,ebx
        stdcall tile_ptr,ebx
        mov     edi,eax
        lea     eax,[edi+TD_NAME]
        invoke  GetPrivateProfileString,sectBuf,_kName,_empty,eax,NAME_LEN,iniPath
        lea     eax,[edi+TD_CMD]
        invoke  GetPrivateProfileString,sectBuf,_kCommand,_empty,eax,CMD_LEN,iniPath
        lea     eax,[edi+TD_ARGS]
        invoke  GetPrivateProfileString,sectBuf,_kArgs,_empty,eax,ARGS_LEN,iniPath
        lea     eax,[edi+TD_ICON]
        invoke  GetPrivateProfileString,sectBuf,_kIcon,_empty,eax,ICON_LEN,iniPath
        cmp     word [edi+TD_NAME],0            ; a tile needs a name for its letter
        jne     @f
        mov     dword [edi+TD_NAME],'?'
@@:     inc     ebx
        jmp     .t
.wall:  invoke  GetPrivateProfileString,_sWall,_kMode,_mBing,pathBuf,32,iniPath
        xor     ebx,ebx
.mode:  invoke  lstrcmpi,pathBuf,[modeNames+ebx*4]
        test    eax,eax
        jz      @f
        inc     ebx
        cmp     ebx,3
        jb      .mode
        mov     ebx,WP_BING
@@:     mov     [wpMode],ebx
        invoke  GetPrivateProfileString,_sWall,_kFile,_empty,wpFile,MAX_PATH,iniPath
        invoke  GetPrivateProfileString,_sWall,_kFolder,_empty,wpFolder,MAX_PATH,iniPath
        invoke  GetPrivateProfileInt,_sWall,_kInterval,60,iniPath
        mov     [wpIntIdx],1
        xor     ecx,ecx
.iv:    cmp     eax,[intervals+ecx*4]
        jne     @f
        mov     [wpIntIdx],ecx
@@:     inc     ecx
        cmp     ecx,INTERVALS
        jb      .iv
        mov     eax,[wpIntIdx]
        mov     eax,[intervals+eax*4]
        mov     [wpInterval],eax
        invoke  GetPrivateProfileInt,_sWall,_kLastBing,0,iniPath
        mov     [lastBing],eax
        ret
endp

proc config_save uses ebx edi
        cinvoke wsprintf,numBuf,_fmtD,[tileCount]
        invoke  WritePrivateProfileString,_sGeneral,_kCount,numBuf,iniPath
        cinvoke wsprintf,numBuf,_fmtD,[closeKey]
        invoke  WritePrivateProfileString,_sGeneral,_kCloseKey,numBuf,iniPath
        mov     eax,[wpMode]
        invoke  WritePrivateProfileString,_sWall,_kMode,[modeNames+eax*4],iniPath
        invoke  WritePrivateProfileString,_sWall,_kFile,wpFile,iniPath
        invoke  WritePrivateProfileString,_sWall,_kFolder,wpFolder,iniPath
        cinvoke wsprintf,numBuf,_fmtD,[wpInterval]
        invoke  WritePrivateProfileString,_sWall,_kInterval,numBuf,iniPath
        cinvoke wsprintf,numBuf,_fmtD,[lastBing]
        invoke  WritePrivateProfileString,_sWall,_kLastBing,numBuf,iniPath
        xor     ebx,ebx
.t:     stdcall tile_section,ebx
        cmp     ebx,[tileCount]
        jae     .del
        stdcall tile_ptr,ebx
        mov     edi,eax
        lea     eax,[edi+TD_NAME]
        invoke  WritePrivateProfileString,sectBuf,_kName,eax,iniPath
        ; GetPrivateProfileString strips one pair of outer quotes: "D:\My film.mkv" would come back unquoted
        lea     eax,[edi+TD_CMD]
        cinvoke wsprintf,pathBuf2,_fmtQuoted,eax
        invoke  WritePrivateProfileString,sectBuf,_kCommand,pathBuf2,iniPath
        lea     eax,[edi+TD_ARGS]
        cinvoke wsprintf,pathBuf2,_fmtQuoted,eax
        invoke  WritePrivateProfileString,sectBuf,_kArgs,pathBuf2,iniPath
        lea     eax,[edi+TD_ICON]
        invoke  WritePrivateProfileString,sectBuf,_kIcon,eax,iniPath
        jmp     .n
.del:   invoke  WritePrivateProfileString,sectBuf,0,0,iniPath   ; drop removed tiles
.n:     inc     ebx
        cmp     ebx,MAXT
        jb      .t
        call    ini_stamp
        ret
endp

; remember the INI write time so our own saves are not taken for external edits
proc ini_stamp
        invoke  GetFileAttributesEx,iniPath,0,fad
        mov     eax,[fad.ftLastWriteTime.dwLowDateTime]
        mov     [iniStamp.dwLowDateTime],eax
        mov     eax,[fad.ftLastWriteTime.dwHighDateTime]
        mov     [iniStamp.dwHighDateTime],eax
        ret
endp

; eax = 1 when the INI was written by someone else (Notepad) since our last stamp
proc ini_changed
        invoke  GetFileAttributesEx,iniPath,0,fad
        test    eax,eax
        jz      .no
        mov     eax,[fad.ftLastWriteTime.dwLowDateTime]
        cmp     eax,[iniStamp.dwLowDateTime]
        jne     .yes
        mov     eax,[fad.ftLastWriteTime.dwHighDateTime]
        cmp     eax,[iniStamp.dwHighDateTime]
        jne     .yes
.no:    xor     eax,eax
        ret
.yes:   mov     eax,1
        ret
endp

; INI edited in Notepad -> reload everything it controls
proc ini_check_reload
        call    ini_changed
        test    eax,eax
        jz      .done
.reload:
        call    ini_stamp
        call    config_load
        call    tiles_load_visuals
        call    layout_home
        mov     eax,[focus]
        cmp     [mode],MODE_HOME
        jne     @f
        cmp     eax,[tileCount]
        jbe     @f
        mov     eax,[tileCount]
        mov     [focus],eax
@@:     cmp     [mode],MODE_HOME
        je      @f
        call    sheet_layout
@@:     call    wallpaper_next
        call    redraw
.done:  ret
endp

proc config_open_notepad
        mov     word [pathBuf],'"'
        invoke  lstrcpy,pathBuf+2,iniPath
        invoke  lstrcat,pathBuf,_quote
        invoke  ShellExecute,[hwnd],0,_notepad,pathBuf,0,SW_SHOWNORMAL
        ret
endp

proc tile_launch uses ebx, i
        stdcall tile_ptr,[i]
        mov     ebx,eax
        invoke  AllowSetForegroundWindow,-1     ; ASFW_ANY: Store apps (e.g. Netflix) are started by a broker, not by us
        lea     eax,[ebx+TD_CMD]
        lea     ecx,[ebx+TD_ARGS]
        invoke  ShellExecute,[hwnd],0,eax,ecx,0,SW_SHOWNORMAL
        cmp     eax,32
        ja      .ok
        invoke  lstrcpy,pathBuf,s_launchErr
        lea     eax,[ebx+TD_CMD]
        invoke  lstrcat,pathBuf,eax
        invoke  MessageBox,[hwnd],pathBuf,_title,MB_ICONWARNING
.ok:    ret
endp

; ---- tile visuals: custom picture, or the program icon, or nothing (letter)
proc tile_free_visual uses ebx, i
        mov     ebx,[i]
        cmp     [tTex+ebx*4],0
        je      @f
        invoke  GdipDeleteBrush,[tTex+ebx*4]
@@:     cmp     [tImg+ebx*4],0
        je      @f
        invoke  GdipDisposeImage,[tImg+ebx*4]
@@:     cmp     [tBuf+ebx*4],0
        je      @f
        invoke  GetProcessHeap
        invoke  HeapFree,eax,0,[tBuf+ebx*4]
@@:     xor     eax,eax
        mov     [tTex+ebx*4],eax
        mov     [tImg+ebx*4],eax
        mov     [tBuf+ebx*4],eax
        mov     [tIsPic+ebx*4],eax
        ret
endp

proc tiles_load_visuals uses ebx
        xor     ebx,ebx
.t:     stdcall tile_free_visual,ebx
        mov     [tileProg+ebx*4],0
        cmp     ebx,[tileCount]
        jae     @f
        stdcall tile_load_visual,ebx
@@:     inc     ebx
        cmp     ebx,MAXT
        jb      .t
        ret
endp

proc tile_load_visual uses ebx esi edi, i
        locals
          img  dd ?
          hic  dd ?
        endl
        mov     ebx,[i]
        stdcall tile_ptr,ebx
        mov     esi,eax
        ; 1) custom picture (relative paths are next to the exe)
        cmp     word [esi+TD_ICON],0
        je      .exe
        lea     eax,[esi+TD_ICON]
        stdcall abs_path,eax
        lea     eax,[img]
        invoke  GdipLoadImageFromFile,pathBuf,eax
        test    eax,eax
        jnz     .exe
        mov     eax,[img]
        mov     [tImg+ebx*4],eax
        mov     [tIsPic+ebx*4],1
        lea     eax,[tIW+ebx*4]
        invoke  GdipGetImageWidth,[img],eax
        lea     eax,[tIH+ebx*4]
        invoke  GdipGetImageHeight,[img],eax
        lea     eax,[tTex+ebx*4]
        invoke  GdipCreateTexture,[img],0,eax
        ret
.exe:   ; 2) web tiles (args with "://") get the letter, not the browser icon
        lea     eax,[esi+TD_ARGS]
        stdcall wfind,eax,_scheme
        test    eax,eax
        jnz     .none
        lea     eax,[esi+TD_CMD]
        stdcall resolve_exe,eax
        test    eax,eax
        jz      .none
        mov     [hic],0
        lea     eax,[hic]
        invoke  PrivateExtractIconsW,pathBuf,0,[uIcon],[uIcon],eax,0,1,0
        cmp     [hic],0
        je      .none
        stdcall icon_to_bitmap,[hic],[uIcon]
        mov     [tImg+ebx*4],eax
        mov     [tBuf+ebx*4],edx
.none:  ret
endp

; pathBuf = absolute form of p
proc abs_path, p
        mov     eax,[p]
        cmp     word [eax+2],':'
        je      .abs
        cmp     word [eax],'\'
        je      .abs
        invoke  lstrcpy,pathBuf,exeDir
        invoke  lstrcat,pathBuf,[p]
        ret
.abs:   invoke  lstrcpyn,pathBuf,[p],1024
        ret
endp

; pathBuf = full path of an exe given as path or bare name (App Paths); eax = 1 if found
proc resolve_exe uses ebx, cmd
        locals
          size dd ?
        endl
        stdcall wfind,[cmd],_backslash
        test    eax,eax
        jz      .apppaths
        stdcall abs_path,[cmd]
        mov     eax,1
        ret
.apppaths:
        invoke  lstrcpy,pathBuf2,_appPaths
        invoke  lstrcat,pathBuf2,[cmd]
        mov     ebx,HKEY_LOCAL_MACHINE
.try:   mov     [size],2048
        lea     eax,[size]
        invoke  RegGetValueW,ebx,pathBuf2,0,2,0,pathBuf,eax      ; RRF_RT_REG_SZ
        test    eax,eax
        jz      .found
        cmp     ebx,HKEY_CURRENT_USER
        je      .no
        mov     ebx,HKEY_CURRENT_USER
        jmp     .try
.found: cmp     word [pathBuf],'"'              ; some installers quote the value
        jne     .yes
        invoke  lstrcpy,pathBuf2,pathBuf+2
        invoke  lstrcpy,pathBuf,pathBuf2
        stdcall wfind,pathBuf,_quote
        test    eax,eax
        jz      .yes
        mov     word [eax],0
.yes:   mov     eax,1
        ret
.no:    xor     eax,eax
        ret
endp

; HICON -> GDI+ bitmap keeping per-pixel alpha; eax = bitmap, edx = pixel memory (owned by caller)
proc icon_to_bitmap uses ebx esi edi, hic,sz
        locals
          ii   ICONINFO
          bmp  dd ?
          dc   dd ?
        endl
        lea     eax,[ii]
        invoke  GetIconInfo,[hic],eax
        mov     eax,[sz]
        imul    eax,eax
        shl     eax,2
        mov     ebx,eax                         ; ebx = bytes
        invoke  GetProcessHeap
        invoke  HeapAlloc,eax,HEAP_ZERO_MEMORY,ebx
        mov     esi,eax
        mov     [bmi.biSize],sizeof.BITMAPINFOHEADER
        mov     eax,[sz]
        mov     [bmi.biWidth],eax
        neg     eax
        mov     [bmi.biHeight],eax
        mov     [bmi.biPlanes],1
        mov     [bmi.biBitCount],32
        mov     [bmi.biCompression],0
        invoke  GetDC,0
        mov     [dc],eax
        invoke  GetDIBits,[dc],[ii.hbmColor],0,[sz],esi,bmi,DIB_RGB
        invoke  ReleaseDC,0,[dc]
        ; shortcut: icons without an alpha channel become fully opaque, upgrade via the AND mask if that ever shows
        mov     edi,esi
        mov     ecx,ebx
        shr     ecx,2
        xor     eax,eax
.a:     or      al,[edi+3]
        add     edi,4
        loop    .a
        test    al,al
        jnz     .mk
        mov     edi,esi
        mov     ecx,ebx
        shr     ecx,2
.o:     mov     byte [edi+3],0FFh
        add     edi,4
        loop    .o
.mk:    mov     eax,[sz]
        shl     eax,2
        lea     ecx,[bmp]
        invoke  GdipCreateBitmapFromScan0,[sz],[sz],eax,PixFmt32ARGB,esi,ecx
        invoke  DeleteObject,[ii.hbmColor]
        invoke  DeleteObject,[ii.hbmMask]
        invoke  DestroyIcon,[hic]
        mov     eax,[bmp]
        mov     edx,esi
        ret
endp
