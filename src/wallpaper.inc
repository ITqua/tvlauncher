; ---------------------------------------------------------------- wallpapers: file / folder slideshow / Bing image of the day

; folder used by the folder and Bing modes
proc wall_folder
        mov     eax,wpFolder
        cmp     [wpMode],WP_BING
        jne     @f
        mov     eax,wallDir
@@:     ret
endp

proc wallpaper_initial
        mov     word [curWall],0
        cmp     [wpMode],WP_FILE
        je      .file
        ; the wallpaper shown last time, if it still exists
        invoke  GetPrivateProfileString,_sWall,_kCurrent,_empty,curWall,1024,iniPath
        cmp     word [curWall],0
        je      .dir
        invoke  GetFileAttributes,curWall
        cmp     eax,-1
        jne     .show
        jmp     .dir
.file:
        invoke  lstrcpyn,curWall,wpFile,MAX_PATH
        jmp     .show
.dir:   call    wall_folder
        mov     ecx,-1                          ; Bing: newest; folder: random
        cmp     [wpMode],WP_BING
        je      @f
        xor     ecx,ecx
@@:     stdcall wall_pick,eax,ecx
.show:  stdcall surface_wallpaper,base,curWall
        ret
endp

proc wallpaper_next
        mov     [wpSecs],0
        cmp     [wpMode],WP_FILE
        jne     .dir
        invoke  lstrcpyn,pathBuf2,wpFile,MAX_PATH
        jmp     .show
.dir:   call    wall_folder
        stdcall wall_pick,eax,0
        test    eax,eax                         ; folder empty or gone (USB, share): keep the current one
        jz      .keep
        invoke  lstrcpyn,pathBuf2,curWall,1024
.show:  stdcall wallpaper_show,pathBuf2
.keep:  ret
        ret
endp

; crossfade to path (instant on the very first frame)
proc wallpaper_show uses ebx, path
        invoke  lstrcpyn,curWall,[path],1024
        call    ini_changed                     ; edited in Notepad meanwhile: keep the old stamp so it reloads
        mov     ebx,eax
        invoke  WritePrivateProfileString,_sWall,_kCurrent,curWall,iniPath   ; start with it next time
        test    ebx,ebx
        jnz     @f
        call    ini_stamp
@@:
        cmp     [base.hdc],0
        jne     @f
        stdcall surface_wallpaper,base,curWall
        call    redraw
        ret
@@:     cmp     [fading],0
        je      @f
        call    fade_finish
@@:     stdcall surface_wallpaper,next,curWall
        mov     [fadeProg],0
        mov     [fading],1
        call    anim_start
        call    redraw
        ret
endp

proc fade_finish
        mov     eax,[base.hdc]                  ; swap base <-> next, drop the old one
        xchg    eax,[next.hdc]
        mov     [base.hdc],eax
        mov     eax,[base.hbm]
        xchg    eax,[next.hbm]
        mov     [base.hbm],eax
        mov     eax,[base.bits]
        xchg    eax,[next.bits]
        mov     [base.bits],eax
        stdcall surface_free,next
        mov     [fading],0
        ret
endp

; curWall = an image from dir: how = -1 newest by name (Bing files are yyyymmdd.jpg), 0 random (not the last one)
; eax = number of images
proc wall_pick uses ebx esi, dir,how
        stdcall wall_scan,[dir],-1              ; no images: curWall keeps the current one
        mov     ebx,eax
        test    ebx,ebx
        jz      .done
        cmp     [how],-1
        jne     .rnd
        invoke  lstrcpy,curWall,[dir]
        invoke  lstrcat,curWall,_backslash
        invoke  lstrcat,curWall,scanNewest
        jmp     .done
.rnd:   invoke  lstrcpyn,prevWall,curWall,1024
        call    rand
        xor     edx,edx
        div     ebx
        mov     esi,edx
        stdcall wall_scan,[dir],esi
        cmp     ebx,1
        je      .done
        invoke  lstrcmpi,curWall,prevWall       ; no repeat in a row (by file, also right after a restart)
        test    eax,eax
        jnz     .done
        inc     esi
        cmp     esi,ebx
        jb      @f
        xor     esi,esi
@@:     stdcall wall_scan,[dir],esi
.done:  mov     eax,ebx
        ret
endp

; enumerate *.jpg/jpeg/png/bmp in dir. want >= 0: curWall = that one's full path.
; Always: scanNewest = greatest name, scanOldest = smallest name. eax = count
proc wall_scan uses ebx esi edi, dir,want
        locals
          h dd ?
        endl
        xor     ebx,ebx
        mov     word [scanNewest],0
        mov     word [scanOldest],0
        mov     eax,[dir]
        cmp     word [eax],0
        je      .done
        invoke  lstrcpy,pathBuf,[dir]
        invoke  lstrcat,pathBuf,_starAll
        invoke  FindFirstFile,pathBuf,fd
        cmp     eax,-1
        je      .done
        mov     [h],eax
.f:     test    [fd.dwFileAttributes],FILE_ATTRIBUTE_DIRECTORY
        jnz     .nx
        stdcall is_image,fd.cFileName
        test    eax,eax
        jz      .nx
        cmp     ebx,[want]
        jne     @f
        invoke  lstrcpy,curWall,[dir]
        invoke  lstrcat,curWall,_backslash
        invoke  lstrcat,curWall,fd.cFileName
@@:     cmp     word [scanNewest],0
        je      .newer
        invoke  lstrcmpi,fd.cFileName,scanNewest
        cmp     eax,0
        jle     @f
.newer: invoke  lstrcpyn,scanNewest,fd.cFileName,MAX_PATH
@@:     cmp     word [scanOldest],0
        je      .older
        invoke  lstrcmpi,fd.cFileName,scanOldest
        cmp     eax,0
        jge     @f
.older: invoke  lstrcpyn,scanOldest,fd.cFileName,MAX_PATH
@@:     inc     ebx
.nx:    invoke  FindNextFile,[h],fd
        test    eax,eax
        jnz     .f
        invoke  FindClose,[h]
.done:  mov     eax,ebx
        ret
endp

proc is_image uses esi, name
        invoke  lstrlen,[name]
        mov     esi,[name]
        lea     esi,[esi+eax*2]
.dot:   cmp     esi,[name]
        jbe     .no
        sub     esi,2
        cmp     word [esi],'.'
        jne     .dot
        irps e, _eJpg _eJpeg _ePng _eBmp {
          invoke lstrcmpi,esi,e
          test   eax,eax
          jz     .yes
        }
.no:    xor     eax,eax
        ret
.yes:   mov     eax,1
        ret
endp

proc rand
        mov     eax,[rndSeed]
        imul    eax,1103515245
        add     eax,12345
        mov     [rndSeed],eax
        shr     eax,8
        ret
endp

; settings: choose the file (file mode) or folder (folder mode)
proc wallpaper_pick_dialog
        locals
          bi BROWSEINFO
        endl
        cmp     [wpMode],WP_FILE
        jne     .folder
        invoke  lstrcpyn,pathBuf,wpFile,MAX_PATH
        mov     [ofn.lStructSize],sizeof.OPENFILENAME
        mov     eax,[hwnd]
        mov     [ofn.hwndOwner],eax
        mov     [ofn.lpstrFilter],_filterImg
        mov     [ofn.lpstrFile],pathBuf
        mov     [ofn.nMaxFile],MAX_PATH
        mov     [ofn.Flags],OFN_FILEMUSTEXIST+OFN_HIDEREADONLY+OFN_NOCHANGEDIR
        invoke  GetOpenFileName,ofn
        test    eax,eax
        jz      .done
        invoke  lstrcpyn,wpFile,pathBuf,MAX_PATH
        jmp     .apply
.folder:
        push    edi
        lea     edi,[bi]
        xor     eax,eax
        mov     ecx,sizeof.BROWSEINFO/4
        rep     stosd
        pop     edi
        mov     eax,[hwnd]
        mov     [bi.hwndOwner],eax
        mov     [bi.pszDisplayName],pathBuf
        mov     [bi.lpszTitle],s_pickDir
        mov     [bi.ulFlags],41h                ; BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE
        lea     eax,[bi]
        invoke  SHBrowseForFolder,eax
        test    eax,eax
        jz      .done
        push    eax
        invoke  SHGetPathFromIDList,eax,wpFolder
        call    [CoTaskMemFree]                 ; frees the pidl pushed above
.apply: call    config_save
        call    wallpaper_next
.done:  ret
endp

; ---- Bing image of the day
proc today                                      ; eax = yyyymmdd
        invoke  GetLocalTime,sysTime
        movzx   eax,[sysTime.wYear]
        imul    eax,100
        movzx   ecx,[sysTime.wMonth]
        add     eax,ecx
        imul    eax,100
        movzx   ecx,[sysTime.wDay]
        add     eax,ecx
        ret
endp

proc bing_maybe_start
        call    today
        cmp     eax,[lastBing]
        je      @f
        stdcall bing_start,0
@@:     ret
endp

; download Bing day idx (0 = today .. 7) in the background; eax = 1 if started
proc bing_start, idx
        xor     eax,eax
        cmp     [bingBusy],0
        jne     .done
        mov     [bingBusy],1
        invoke  CreateThread,0,0,bing_thread,[idx],0,0
        test    eax,eax
        jz      .fail
        invoke  CloseHandle,eax
        mov     eax,1
        ret
.fail:  mov     [bingBusy],0
.done:  ret
endp

; "next wallpaper" (button and timer): Bing first fills its cache with older days, then cycles the cache
proc wallpaper_advance
        cmp     [wpMode],WP_BING
        jne     .next
        stdcall wall_scan,wallDir,-1
        cmp     eax,8
        jae     .next
        stdcall bing_start,eax                  ; n cached -> fetch day n
        test    eax,eax
        jz      .next
        mov     [bingNextReq],1                 ; bing_done shows it, or falls back to the cache
        ret
.next:  call    wallpaper_next
        ret
endp

; worker thread: download Bing day param to wallpapers\yyyymmdd.jpg, then post WM_BING_DONE; eax = ok
proc bing_thread uses ebx esi edi, param
        locals
          net   dd ?
          url   dd ?
          file  dd ?
          got   dd ?
          total dd ?
          date  dd ?
          ok    dd ?
        endl
        mov     [ok],0
        mov     [date],0
        invoke  InternetOpenW,_agent,0,0,0,0
        mov     [net],eax
        test    eax,eax
        jz      .post
        ; 1) metadata JSON
.meta:  cinvoke wsprintf,bingApi,_bingApiFmt,[param]
        stdcall net_read_all,[net],bingApi,bingJson,BING_JSON_MAX
        test    eax,eax
        jz      .close
        stdcall json_field,_jStart,bingTok,16
        test    eax,eax
        jz      .close
        stdcall atoi8,bingTok
        mov     [date],eax
        test    eax,eax                         ; not a yyyymmdd date: never save "0.jpg"
        jz      .close
        stdcall json_field,_jUrlbase,bingTok,512
        test    eax,eax
        jz      .close
        cmp     byte [bingTok],'/'              ; a path on www.bing.com, never "@other.host/..."
        jne     .close
        ; 2) target path wallpapers\yyyymmdd.jpg
        invoke  CreateDirectory,wallDir,0
        cinvoke wsprintf,bingPath,_fmtBingFile,wallDir,[date]
        invoke  GetFileAttributes,bingPath
        cmp     eax,-1
        je      @f
        mov     [ok],1                          ; already there: nothing new to show
        cmp     [param],0                       ; filling the cache: day n can be a day we have after a gap
        je      .close                          ; (PC off a few days), so try the next older one, up to day 7
        cmp     [param],7
        jae     .close
        inc     [param]
        mov     [ok],0
        jmp     .meta
@@:     ; 3) image URL = https://www.bing.com + urlbase + _1920x1080.jpg
        invoke  lstrcpy,bingUrl,_bingHost
        invoke  lstrlen,bingUrl
        lea     edi,[bingUrl+eax*2]
        mov     esi,bingTok
.cp:    movzx   eax,byte [esi]
        stosw
        inc     esi
        test    eax,eax
        jnz     .cp
        invoke  lstrcat,bingUrl,_bingSize
        ; 4) download to .part, check JPEG magic, rename
        invoke  InternetOpenUrlW,[net],bingUrl,0,0,84000000h,0   ; RELOAD | NO_CACHE_WRITE
        mov     [url],eax
        test    eax,eax
        jz      .close
        invoke  lstrcpy,bingPart,bingPath
        invoke  lstrcat,bingPart,_part
        invoke  CreateFile,bingPart,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0
        mov     [file],eax
        cmp     eax,-1
        je      .curl
        mov     [total],0
.rd:    lea     eax,[got]
        invoke  InternetReadFile,[url],bingJson,BING_JSON_MAX,eax
        test    eax,eax
        jz      .rdfail                         ; connection dropped: never keep a half image
        cmp     [got],0
        je      .wdone
        cmp     [total],0
        jne     @f
        cmp     word [bingJson],0D8FFh          ; JPEG starts FF D8
        jne     .wdone
@@:     mov     eax,[got]
        add     [total],eax
        cmp     [total],20000000                ; a 1080p JPEG is < 1 MB
        ja      .rdfail
        lea     eax,[got]
        invoke  WriteFile,[file],bingJson,[got],eax,0
        test    eax,eax
        jnz     .rd                             ; disk full: drop the file
.rdfail:
        invoke  CloseHandle,[file]
        jmp     .bad
.wdone: invoke  CloseHandle,[file]
        cmp     [total],10000
        jb      .bad
        invoke  MoveFileEx,bingPart,bingPath,MOVEFILE_REPLACE_EXISTING_
        test    eax,eax
        jz      .bad
        mov     [ok],2                          ; 2 = new file
        jmp     .curl
.bad:   invoke  DeleteFile,bingPart
.curl:  invoke  InternetCloseHandle,[url]
.close: invoke  InternetCloseHandle,[net]
.post:  mov     eax,[param]
        shl     eax,8
        or      eax,[ok]
        invoke  PostMessage,[hwnd],WM_BING_DONE,[date],eax
        mov     eax,[ok]
        ret
endp

; read a whole URL into buf (max-1 bytes, 0-terminated); eax = bytes or 0
proc net_read_all uses ebx, net,url,buf,max
        locals
          h   dd ?
          got dd ?
        endl
        invoke  InternetOpenUrlW,[net],[url],0,0,84000000h,0
        mov     [h],eax
        test    eax,eax
        jz      .fail
        xor     ebx,ebx
.r:     mov     ecx,[max]
        dec     ecx
        sub     ecx,ebx
        jz      .fin
        mov     eax,[buf]
        add     eax,ebx
        lea     edx,[got]
        invoke  InternetReadFile,[h],eax,ecx,edx
        test    eax,eax
        jz      .fin
        cmp     [got],0
        je      .fin
        add     ebx,[got]
        jmp     .r
.fin:   mov     eax,[buf]
        mov     byte [eax+ebx],0
        invoke  InternetCloseHandle,[h]
        mov     eax,ebx
        ret
.fail:  xor     eax,eax
        ret
endp

; copy the string value of "key":"..." from bingJson into out (ASCII, max bytes); eax = 1 if found
proc json_field uses esi edi, key,out,max
        mov     esi,bingJson
.s:     mov     al,[esi]
        test    al,al
        jz      .no
        mov     edi,[key]
        mov     edx,esi
.m:     mov     al,[edi]
        test    al,al
        jz      .hit
        cmp     al,[edx]
        jne     .adv
        inc     edi
        inc     edx
        jmp     .m
.adv:   inc     esi
        jmp     .s
.hit:   mov     edi,[out]
        mov     ecx,[max]
        dec     ecx
.c:     mov     al,[edx]
        cmp     al,'"'
        je      .fin
        test    al,al
        jz      .fin
        mov     [edi],al
        inc     edi
        inc     edx
        loop    .c
.fin:   mov     byte [edi],0
        mov     eax,1
        ret
.no:    xor     eax,eax
        ret
endp

proc atoi8 uses esi, s                          ; 8 ASCII digits -> number
        mov     esi,[s]
        xor     eax,eax
        mov     ecx,8
.d:     movzx   edx,byte [esi]
        sub     edx,'0'
        cmp     edx,9
        ja      .bad
        imul    eax,10
        add     eax,edx
        inc     esi
        loop    .d
        ret
.bad:   xor     eax,eax
        ret
endp

proc bing_done uses ebx, date,info              ; info = ok | idx shl 8
        mov     [bingBusy],0
        movzx   ebx,byte [info]                 ; ebx = ok
        test    ebx,ebx
        jz      .fallback
        cmp     [date],0
        je      .fallback
        cmp     byte [info+1],0
        jne     .prune                          ; older day: not today's check
        call    today                           ; local date: Bing's own date can lag behind it
        mov     [lastBing],eax
        ; one key only, unstamped: a full config_save here would overwrite tiles the user is editing in Notepad
        cinvoke wsprintf,numBuf,_fmtD,eax
        invoke  WritePrivateProfileString,_sWall,_kLastBing,numBuf,iniPath
.prune: ; keep the 8 newest
        stdcall wall_scan,wallDir,-1
        cmp     eax,8
        jbe     .show
        invoke  lstrcpy,pathBuf2,wallDir
        invoke  lstrcat,pathBuf2,_backslash
        invoke  lstrcat,pathBuf2,scanOldest
        invoke  DeleteFile,pathBuf2
        test    eax,eax
        jnz     .prune
.show:  cmp     ebx,2
        jne     .fallback
        cmp     [wpMode],WP_BING
        jne     .done
        mov     [bingNextReq],0
        cinvoke wsprintf,pathBuf2,_fmtBingFile,wallDir,[date]
        invoke  GetForegroundWindow
        cmp     eax,[hwnd]
        je      @f
        invoke  lstrcpy,bingNew,pathBuf2
        mov     [wpPending],2                   ; 2 = show bingNew when the launcher is back
        jmp     .done
@@:     stdcall wallpaper_show,pathBuf2
        jmp     .done
.fallback:                                      ; nothing new: a requested "next" cycles the cache
        cmp     [bingNextReq],0
        je      .done
        mov     [bingNextReq],0
        call    wallpaper_next
.done:  ret
endp
