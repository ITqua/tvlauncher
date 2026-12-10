; ---------------------------------------------------------------- tvlauncher.exe /selftest : exit code = number of failed checks

macro check cond
{ local ok
  cond
  jz ok
  inc [stFails]
  ok: }

proc self_test uses esi edi
        ; Bing JSON parsing
        mov     esi,stJson
        mov     edi,bingJson
        mov     ecx,stJsonLen
        rep     movsb
        stdcall json_field,_jStart,bingTok,16
        check   <dec eax>                       ; found -> 1
        stdcall atoi8,bingTok
        check   <cmp eax,20261210>
        stdcall json_field,_jUrlbase,bingTok,512
        invoke  lstrcmpA,bingTok,stUrlbase
        check   <test eax,eax>
        stdcall json_field,stMissing,bingTok,16
        check   <test eax,eax>                  ; absent key -> 0
        stdcall atoi8,stBadDate
        check   <test eax,eax>                  ; non-digits -> 0 (never a path)
        ; color / easing math
        stdcall darken,0FFE11D48h
        check   <cmp eax,0FFA81536h>
        stdcall ease,0
        check   <test eax,eax>
        stdcall ease,1000
        check   <cmp eax,1000>
        ; file filters and search
        stdcall is_image,stJpgUpper
        check   <dec eax>
        stdcall is_image,stTxt
        check   <test eax,eax>
        stdcall wfind,qaNetflix,_scheme
        test    eax,eax
        setz    al                              ; al = 0 when found
        check   <test al,al>
        ; shelf layout: 5 per row, the 6th tile starts row 2 under the 1st
        mov     [uTile],200
        mov     [uGap],32
        mov     [uPad],32
        mov     [tileCount],7
        call    layout_home
        mov     eax,[tileY+4*4]
        check   <cmp eax,[tileY]>               ; 5th: same row
        mov     eax,[tileX+5*4]
        check   <cmp eax,[tileX]>               ; 6th: under the 1st
        mov     eax,[tileY+5*4]
        cmp     eax,[tileY]
        setle   al
        check   <test al,al>                    ; ... and below it
        ; INI round-trip keeps a fully quoted value (config_save wraps it in one more pair)
        invoke  GetTempPath,MAX_PATH,pathBuf
        invoke  lstrcat,pathBuf,stIni
        cinvoke wsprintf,pathBuf2,_fmtQuoted,stQuoted
        invoke  WritePrivateProfileString,_sGeneral,_kArgs,pathBuf2,pathBuf
        invoke  GetPrivateProfileString,_sGeneral,_kArgs,_empty,selBuf,64,pathBuf
        invoke  DeleteFile,pathBuf
        invoke  lstrcmp,selBuf,stQuoted
        check   <test eax,eax>
        ; Back key: exe name of a window from its full path
        stdcall basename,stPath
        invoke  lstrcmp,eax,stExe
        check   <test eax,eax>
        mov     eax,[stFails]
        ret
endp
