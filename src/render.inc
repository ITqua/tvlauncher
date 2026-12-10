; ---------------------------------------------------------------- rendering (GDI+ onto a 32-bpp back buffer)

; eax = design value (1080p pixels) scaled to the screen height
proc U, v
        mov     eax,[v]
        imul    eax,[scrH]
        add     eax,540
        cdq
        mov     ecx,1080
        idiv    ecx
        test    eax,eax
        jnz     @f
        inc     eax                             ; never 0 (paths, pens)
@@:     ret
endp

; ease-out cubic on 0..1000
proc ease, t
        mov     eax,1000
        sub     eax,[t]
        mov     ecx,eax
        imul    eax,ecx
        imul    eax,ecx                         ; (1000-t)^3 <= 1e9
        cdq
        mov     ecx,1000000
        idiv    ecx
        neg     eax
        add     eax,1000
        ret
endp

proc metrics_init uses ebx esi
        mov     esi,metricTable
.m:     mov     ebx,[esi]
        test    ebx,ebx
        jz      .fonts
        stdcall U,dword [esi+4]
        mov     [ebx],eax
        add     esi,8
        jmp     .m
.fonts: mov     esi,fontTable
.f:     mov     ebx,[esi]
        test    ebx,ebx
        jz      .rest
        stdcall U,dword [esi+8]
        stdcall make_font,dword [esi+4],eax
        mov     [ebx],eax
        add     esi,12
        jmp     .f
.rest:  invoke  GdipCreateFontFamilyFromName,fnIcons,0,famIcons
        invoke  GdipCreateSolidFill,C_WHITE,gBrush
        invoke  GdipCreatePath,0,gPath
        invoke  GdipCreateStringFormat,StrFmtNoWrap,0,gFmt
        stdcall surface_new,back
        call    make_cursor
        ret
endp

proc metrics_free uses ebx esi
        mov     esi,fontTable
.f:     mov     ebx,[esi]
        test    ebx,ebx
        jz      .rest
        invoke  GdipDeleteFont,dword [ebx]
        add     esi,12
        jmp     .f
.rest:  invoke  GdipDeleteFontFamily,[famIcons]
        invoke  GdipDeleteBrush,[gBrush]
        invoke  GdipDeletePath,[gPath]
        invoke  GdipDeleteStringFormat,[gFmt]   ; else one leaks per resolution change (TV hotplug)
        stdcall surface_free,back
        cmp     [fading],0
        je      @f
        call    fade_finish
@@:     invoke  DestroyCursor,[hCursor]
        ret
endp

proc make_font uses ebx, family,px
        locals
          fam dd ?
          fnt dd ?
        endl
        mov     [fnt],0
        lea     eax,[fam]
        invoke  GdipCreateFontFamilyFromName,[family],0,eax
        test    eax,eax
        jnz     .done
        i2f     tmpF,[px]
        lea     eax,[fnt]
        invoke  GdipCreateFont,[fam],[tmpF],0,UnitPixel,eax
        invoke  GdipDeleteFontFamily,[fam]
.done:  mov     eax,[fnt]
        ret
endp

; ---- surfaces: screen-sized 32-bpp DIB sections selected into memory DCs
proc surface_new uses ebx, s
        mov     ebx,[s]
        mov     [bmi.biSize],sizeof.BITMAPINFOHEADER
        mov     eax,[scrW]
        mov     [bmi.biWidth],eax
        mov     eax,[scrH]
        neg     eax
        mov     [bmi.biHeight],eax              ; top-down
        mov     [bmi.biPlanes],1
        mov     [bmi.biBitCount],32
        mov     [bmi.biCompression],0
        invoke  CreateCompatibleDC,0
        mov     [ebx+SURF.hdc],eax
        lea     eax,[ebx+SURF.bits]
        invoke  CreateDIBSection,0,bmi,DIB_RGB,eax,0,0
        mov     [ebx+SURF.hbm],eax
        invoke  SelectObject,dword [ebx+SURF.hdc],eax
        ret
endp

proc surface_free uses ebx, s
        mov     ebx,[s]
        cmp     [ebx+SURF.hdc],0
        je      .done
        invoke  DeleteDC,dword [ebx+SURF.hdc]
        invoke  DeleteObject,dword [ebx+SURF.hbm]
        mov     [ebx+SURF.hdc],0
        mov     [ebx+SURF.hbm],0
.done:  ret
endp

; paint a wallpaper (cover-cropped) plus the readability scrims into surface s; empty/bad path = gradient
proc surface_wallpaper uses ebx esi edi, s,path
        locals
          g   dd ?
          img dd ?
          iw  dd ?
          ih  dd ?
          sx  dd ?
          sy  dd ?
          sw  dd ?
          sh  dd ?
        endl
        mov     ebx,[s]
        cmp     [ebx+SURF.hdc],0
        jne     @f
        stdcall surface_new,ebx
@@:     lea     eax,[g]
        invoke  GdipCreateFromHDC,dword [ebx+SURF.hdc],eax
        invoke  GdipSetInterpolationMode,[g],InterpHQBicubic
        mov     [img],0
        mov     eax,[path]
        cmp     word [eax],0
        je      .gradient
        lea     eax,[img]
        ; shortcut: full-size decode, peak RAM ~ 4*w*h (24 MP photo ~ 96 MB); use WIC scaled decode if folder photos exceed ~4 MP
        invoke  GdipLoadImageFromFile,[path],eax
        test    eax,eax
        jnz     .gradient
        lea     eax,[iw]
        invoke  GdipGetImageWidth,[img],eax
        lea     eax,[ih]
        invoke  GdipGetImageHeight,[img],eax
        cmp     [iw],0
        je      .gradient
        cmp     [ih],0
        je      .gradient
        ; cover: crop the image to the screen aspect ratio
        mov     eax,[scrW]
        imul    eax,[ih]
        mov     ecx,[scrH]
        imul    ecx,[iw]
        cmp     eax,ecx
        jbe     .taller
        mov     eax,[iw]                        ; screen is wider: full width, crop height
        mov     [sw],eax
        imul    eax,[scrH]
        xor     edx,edx
        div     [scrW]
        mov     [sh],eax
        mov     [sx],0
        mov     eax,[ih]
        sub     eax,[sh]
        shr     eax,1
        mov     [sy],eax
        jmp     .draw
.taller:
        mov     eax,[ih]
        mov     [sh],eax
        imul    eax,[scrW]
        xor     edx,edx
        div     [scrH]
        mov     [sw],eax
        mov     [sy],0
        mov     eax,[iw]
        sub     eax,[sw]
        shr     eax,1
        mov     [sx],eax
.draw:  invoke  GdipDrawImageRectRectI,[g],[img],0,0,[scrW],[scrH],[sx],[sy],[sw],[sh],UnitPixel,0,0,0
        invoke  GdipDisposeImage,[img]
        jmp     .scrim
.gradient:
        cmp     [img],0
        je      @f
        invoke  GdipDisposeImage,[img]
@@:     stdcall fill_vgrad,[g],0,0,[scrW],[scrH],0FF0F0F23h,0FF1E1B4Bh
.scrim: ; top band for the pill, bottom 60 % darkening for the shelf
        stdcall fill_vgrad,[g],0,0,[scrW],[uTopScrim],26000000h,0
        mov     eax,[scrH]
        imul    eax,4
        xor     edx,edx
        mov     ecx,10
        div     ecx
        mov     esi,eax
        mov     edi,[scrH]
        sub     edi,esi
        stdcall fill_vgrad,[g],0,esi,[scrW],edi,0,99000000h
        invoke  GdipDeleteGraphics,[g]
        ret
endp

; vertical linear gradient c1 (top) -> c2 (bottom) over a rectangle
proc fill_vgrad, g,x,y,w,h,c1,c2
        locals
          br dd ?
        endl
        mov     eax,[x]
        mov     [pts],eax
        mov     [pts+8],eax
        mov     eax,[y]
        dec     eax                             ; 1 px outside: avoids the wrap seam on the first row
        mov     [pts+4],eax
        mov     eax,[y]
        add     eax,[h]
        inc     eax
        mov     [pts+12],eax
        lea     eax,[br]
        invoke  GdipCreateLineBrushI,pts,pts+8,[c1],[c2],0,eax
        invoke  GdipFillRectangleI,[g],[br],[x],[y],[w],[h]
        invoke  GdipDeleteBrush,[br]
        ret
endp

; ---- path / text helpers (use gG, the graphics of the current frame)
proc rr_path uses ebx esi edi, x,y,w,h,r
        mov     ebx,[r]
        lea     esi,[ebx*2]                     ; esi = diameter
        invoke  GdipResetPath,[gPath]
        invoke  GdipAddPathArcI,[gPath],[x],[y],esi,esi,[f180],[f90]
        mov     edi,[x]
        add     edi,[w]
        sub     edi,esi
        invoke  GdipAddPathArcI,[gPath],edi,[y],esi,esi,[f270],[f90]
        mov     eax,[y]
        add     eax,[h]
        sub     eax,esi
        invoke  GdipAddPathArcI,[gPath],edi,eax,esi,esi,[f0],[f90]
        mov     eax,[y]
        add     eax,[h]
        sub     eax,esi
        invoke  GdipAddPathArcI,[gPath],[x],eax,esi,esi,[f90],[f90]
        invoke  GdipClosePathFigure,[gPath]
        ret
endp

proc fill_rr, x,y,w,h,r,color
        stdcall rr_path,[x],[y],[w],[h],[r]
        invoke  GdipSetSolidFillColor,[gBrush],[color]
        invoke  GdipFillPath,[gG],[gBrush],[gPath]
        ret
endp

proc stroke_rr, x,y,w,h,r,color,width
        locals
          pen dd ?
        endl
        stdcall rr_path,[x],[y],[w],[h],[r]
        i2f     tmpF,[width]
        lea     eax,[pen]
        invoke  GdipCreatePen1,[color],[tmpF],UnitPixel,eax
        invoke  GdipDrawPath,[gG],[pen],[gPath]
        invoke  GdipDeletePen,[pen]
        ret
endp

proc fill_rect, x,y,w,h,color
        invoke  GdipSetSolidFillColor,[gBrush],[color]
        invoke  GdipFillRectangleI,[gG],[gBrush],[x],[y],[w],[h]
        ret
endp

proc set_rf, x,y,w,h
        i2f     rcf,[x]
        i2f     rcf+4,[y]
        i2f     rcf+8,[w]
        i2f     rcf+12,[h]
        ret
endp

; text in a box; align = AlignNear/Center/Far horizontally, always centered vertically
proc draw_text, str,font,x,y,w,h,align,color
        stdcall set_rf,[x],[y],[w],[h]
        invoke  GdipSetStringFormatAlign,[gFmt],[align]
        invoke  GdipSetStringFormatLineAlign,[gFmt],AlignCenter
        invoke  GdipSetSolidFillColor,[gBrush],[color]
        invoke  GdipDrawString,[gG],[str],-1,[font],rcf,[gFmt],[gBrush]
        ret
endp

; icon glyph centered by its real ink bounds (DrawString centers the line box, which is off for Segoe MDL2 glyphs)
proc draw_glyph, str,x,y,w,h,color
        locals
          cx_ dd ?
          cy_ dd ?
        endl
        i2f     tmpF,[uPillIcon]                ; em size in px
        stdcall set_rf,0,0,1000,1000
        invoke  GdipResetPath,[gPath]
        invoke  GdipAddPathString,[gPath],[str],-1,[famIcons],0,[tmpF],rcf,0
        invoke  GdipGetPathWorldBounds,[gPath],rcf2,0,0
        mov     eax,[w]
        shr     eax,1
        add     eax,[x]
        i2f     cx_,eax
        mov     eax,[h]
        shr     eax,1
        add     eax,[y]
        i2f     cy_,eax
        fld     dword [cx_]                     ; origin = center - (bounds.x + bounds.w/2)
        fsub    dword [rcf2]
        fld     dword [rcf2+8]
        fmul    dword [fHalf]
        fsubp   st1,st0
        fstp    dword [rcf]
        fld     dword [cy_]
        fsub    dword [rcf2+4]
        fld     dword [rcf2+12]
        fmul    dword [fHalf]
        fsubp   st1,st0
        fstp    dword [rcf+4]
        invoke  GdipResetPath,[gPath]
        invoke  GdipAddPathString,[gPath],[str],-1,[famIcons],0,[tmpF],rcf,0
        invoke  GdipSetSolidFillColor,[gBrush],[color]
        invoke  GdipFillPath,[gG],[gBrush],[gPath]
        ret
endp

; eax = rendered width of str in px
proc measure_text, str,font
        stdcall set_rf,0,0,10000,1000
        invoke  GdipSetStringFormatAlign,[gFmt],AlignNear
        invoke  GdipMeasureString,[gG],[str],-1,[font],rcf,[gFmt],rcf2,0,0
        fld     dword [rcf2+8]
        fistp   dword [tmpF]
        mov     eax,[tmpF]
        ret
endp

; ---- layout of the home screen (shelf + tiles)
proc layout_home uses ebx esi edi
        mov     eax,[tileCount]
        cmp     eax,COLS
        jbe     @f
        mov     eax,COLS
@@:     mov     [cols],eax
        mov     eax,[tileCount]
        add     eax,COLS-1
        xor     edx,edx
        mov     ecx,COLS
        div     ecx
        mov     [rows],eax
        ; shelf size
        mov     eax,[cols]
        imul    eax,[uTile]
        mov     ecx,[cols]
        dec     ecx
        imul    ecx,[uGap]
        add     eax,ecx
        mov     ecx,[uPad]
        lea     eax,[eax+ecx*2]
        mov     [shelfW],eax
        mov     eax,[rows]
        imul    eax,[uTile]
        mov     ecx,[rows]
        dec     ecx
        imul    ecx,[uGap]
        add     eax,ecx
        mov     ecx,[uPad]
        lea     eax,[eax+ecx*2]
        mov     [shelfH],eax
        mov     eax,[scrW]
        sub     eax,[shelfW]
        sar     eax,1
        mov     [shelfX],eax
        mov     eax,[scrH]
        sub     eax,[uSafe]
        sub     eax,[shelfH]
        mov     [shelfY],eax
        ; tiles, row-major, left-aligned rows
        mov     esi,[uTile]
        add     esi,[uGap]                      ; pitch
        xor     ebx,ebx
.t:     cmp     ebx,[tileCount]
        jae     .done
        mov     eax,ebx
        xor     edx,edx
        mov     ecx,COLS
        div     ecx                             ; eax = row, edx = column
        imul    eax,esi                         ; two-operand imul keeps edx
        add     eax,[shelfY]
        add     eax,[uPad]
        mov     [tileY+ebx*4],eax
        imul    edx,esi
        add     edx,[shelfX]
        add     edx,[uPad]
        mov     [tileX+ebx*4],edx
        inc     ebx
        jmp     .t
.done:  ret
endp

; ---- one frame into the back buffer
; shortcut: every frame is redrawn in full (~2 blits + GDI+), fine at 1080p; repaint only the tile rect if a weak PC stutters
proc render uses ebx esi
        invoke  BitBlt,[back.hdc],0,0,[scrW],[scrH],[base.hdc],0,0,SRCCOPY_
        cmp     [fading],0
        je      .ui
        stdcall ease,[fadeProg]
        imul    eax,255
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        shl     eax,16                          ; BLENDFUNCTION: SourceConstantAlpha
        invoke  AlphaBlend,[back.hdc],0,0,[scrW],[scrH],[next.hdc],0,0,[scrW],[scrH],eax
.ui:    invoke  GdipCreateFromHDC,[back.hdc],gG
        invoke  GdipSetSmoothingMode,[gG],SmoothingAntiAlias
        invoke  GdipSetTextRenderingHint,[gG],TextHintAAGridFit
        invoke  GdipSetInterpolationMode,[gG],InterpHQBicubic
        ; shelf
        stdcall fill_rr,[shelfX],[shelfY],[shelfW],[shelfH],[uShelfR],C_GLASS
        stdcall stroke_rr,[shelfX],[shelfY],[shelfW],[shelfH],[uShelfR],C_GLASSLINE,[uLine]
        ; resting tiles first, animated (focused) ones on top
        xor     ebx,ebx
.t1:    cmp     ebx,[tileCount]
        jae     .t2s
        cmp     [tileProg+ebx*4],0
        jne     @f
        stdcall draw_tile,ebx
@@:     inc     ebx
        jmp     .t1
.t2s:   xor     ebx,ebx
.t2:    cmp     ebx,[tileCount]
        jae     .pill
        cmp     [tileProg+ebx*4],0
        je      @f
        stdcall draw_tile,ebx
@@:     inc     ebx
        jmp     .t2
.pill:  call    draw_pill
        cmp     [sheetProg],0
        je      .done
        call    draw_sheet
        cmp     [mode],MODE_CONFIRM
        jne     .done
        call    draw_confirm
.done:  invoke  GdipDeleteGraphics,[gG]
        ret
endp

proc draw_tile uses ebx esi edi, i
        locals
          e   dd ?
          s   dd ?
          x   dd ?
          y   dd ?
          r   dd ?
          k   dd ?
          sc  dd ?
        endl
        mov     ebx,[i]
        stdcall ease,[tileProg+ebx*4]
        mov     [e],eax
        imul    eax,120
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        add     eax,1000
        mov     [sc],eax                        ; scale per mille: 1000..1120
        imul    eax,[uTile]
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        mov     [s],eax
        mov     ecx,[uTile]
        sub     ecx,eax
        sar     ecx,1                           ; (tile - s)/2, negative when grown
        mov     eax,[tileX+ebx*4]
        add     eax,ecx
        mov     [x],eax
        mov     eax,[tileY+ebx*4]
        add     eax,ecx
        mov     [y],eax
        mov     eax,[uTileR]
        imul    eax,[sc]
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        mov     [r],eax

        ; soft shadow: 3 widening layers, fading with the focus progress
        cmp     [e],0
        je      .body
        mov     [k],3
.sh:    mov     esi,[k]
        imul    esi,[uShadowStep]               ; esi = spread
        mov     eax,[k]
        mov     eax,[shadowAlpha+eax*4-4]
        imul    eax,[e]
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        shl     eax,24
        mov     edi,eax                         ; edi = ARGB black with alpha
        mov     eax,[x]
        sub     eax,esi
        mov     ecx,[y]
        sub     ecx,esi
        add     ecx,[uShadowY]
        mov     edx,[s]
        lea     edx,[edx+esi*2]
        push    edi
        mov     edi,[r]
        add     edi,esi
        stdcall fill_rr,eax,ecx,edx,edx,edi
        dec     [k]
        jnz     .sh

.body:  cmp     [tIsPic+ebx*4],0
        je      .plain
        ; picture: cover-fill through a texture brush
        mov     eax,[tIW+ebx*4]                 ; cover: scale = s / min(iw, ih)
        cmp     eax,[tIH+ebx*4]
        ja      .byH
        i2f     tmpF,[s]
        fld     dword [tmpF]
        fild    dword [tIW+ebx*4]
        jmp     .sc
.byH:   i2f     tmpF,[s]
        fld     dword [tmpF]
        fild    dword [tIH+ebx*4]
.sc:    fdivp   st1,st0
        fstp    dword [tmpF]                    ; tmpF = scale
        invoke  GdipResetTextureTransform,[tTex+ebx*4]
        invoke  GdipScaleTextureTransform,[tTex+ebx*4],[tmpF],[tmpF],MatrixOrderAppend
        ; offset = x + (s - iw*scale)/2
        fild    dword [tIW+ebx*4]
        fmul    dword [tmpF]
        fild    dword [s]
        fsubrp  st1,st0
        fld1
        fadd    st0,st0
        fdivp   st1,st0
        fild    dword [x]
        faddp   st1,st0
        fstp    dword [tmpF2]
        fild    dword [tIH+ebx*4]
        fmul    dword [tmpF]
        fild    dword [s]
        fsubrp  st1,st0
        fld1
        fadd    st0,st0
        fdivp   st1,st0
        fild    dword [y]
        faddp   st1,st0
        fstp    dword [tmpF]
        invoke  GdipTranslateTextureTransform,[tTex+ebx*4],[tmpF2],[tmpF],MatrixOrderAppend
        stdcall rr_path,[x],[y],[s],[s],[r]
        invoke  GdipFillPath,[gG],[tTex+ebx*4],[gPath]
        jmp     .ring

.plain: ; colored gradient + icon (or first letter) + name
        mov     eax,[tileColors+ebx*4]
        stdcall darken,eax
        mov     esi,eax
        mov     eax,[x]
        mov     [pts],eax
        mov     [pts+8],eax
        mov     eax,[y]
        dec     eax
        mov     [pts+4],eax
        add     eax,[s]
        add     eax,2
        mov     [pts+12],eax
        lea     eax,[k]
        invoke  GdipCreateLineBrushI,pts,pts+8,[tileColors+ebx*4],esi,0,eax
        stdcall rr_path,[x],[y],[s],[s],[r]
        invoke  GdipFillPath,[gG],[k],[gPath]
        invoke  GdipDeleteBrush,[k]
        ; content block: icon area 0..72 % of the tile, name 72..92 %
        mov     eax,[s]
        imul    eax,72
        xor     edx,edx
        mov     ecx,100
        div     ecx
        mov     edi,eax                         ; edi = icon area height
        cmp     [tImg+ebx*4],0
        je      .letter
        mov     eax,[uIcon]
        imul    eax,[sc]
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        mov     esi,eax                         ; icon size
        mov     eax,[s]
        sub     eax,esi
        sar     eax,1
        add     eax,[x]
        mov     ecx,edi
        sub     ecx,esi
        sar     ecx,1
        add     ecx,[y]
        mov     edx,[uIconUp]
        shr     edx,1
        add     ecx,edx                         ; sit a bit lower than the area center
        invoke  GdipDrawImageRectI,[gG],[tImg+ebx*4],eax,ecx,esi,esi
        jmp     .name
.letter:
        imul    eax,ebx,TD_SIZE
        lea     esi,[tiles+eax+TD_NAME]
        mov     ax,[esi]
        mov     [letter],ax
        mov     word [letter+2],0
        stdcall draw_text,letter,[fLetter],[x],[y],[s],edi,AlignCenter,C_WHITE
.name:  imul    eax,ebx,TD_SIZE
        lea     esi,[tiles+eax+TD_NAME]
        mov     eax,[y]
        add     eax,edi
        mov     ecx,[s]
        imul    ecx,20
        push    eax
        mov     eax,ecx
        xor     edx,edx
        mov     ecx,100
        div     ecx
        mov     ecx,eax
        pop     eax
        stdcall draw_text,esi,[fName],[x],eax,[s],ecx,AlignCenter,C_WHITE

.ring:  cmp     [e],0                           ; white focus ring fading in with the focus
        je      .done
        mov     eax,[e]
        imul    eax,255
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        shl     eax,24
        or      eax,0FFFFFFh
        stdcall focus_ring,[x],[y],[s],[s],[r],eax
.done:  ret
endp

; 75 % brightness of an ARGB color: x*3/4 per channel = (x>>1 & 7F) + (x>>2 & 3F)
proc darken, c
        mov     eax,[c]
        mov     edx,eax
        and     edx,0FF000000h
        and     eax,0FFFFFFh
        mov     ecx,eax
        shr     eax,1
        and     eax,7F7F7Fh
        shr     ecx,2
        and     ecx,3F3F3Fh
        add     eax,ecx
        or      eax,edx
        ret
endp

; top-right pill: date, time, network glyph, gear button
proc draw_pill uses ebx esi edi
        locals
          dw_ dd ?
          tw  dd ?
          px  dd ?
          pw  dd ?
          x   dd ?
          gx  dd ?
          gy  dd ?
        endl
        invoke  GetDateFormat,LOCALE_USER_DEFAULT,0,0,_fmtDate,dateBuf,64
        invoke  GetTimeFormat,LOCALE_USER_DEFAULT,0,0,_fmtTime,timeBuf,32
        stdcall measure_text,dateBuf,[fDate]
        mov     [dw_],eax
        stdcall measure_text,timeBuf,[fTime]
        mov     [tw],eax
        mov     eax,[uPillPadL]
        add     eax,[dw_]
        add     eax,[uPillGap]
        add     eax,[tw]
        add     eax,[uPillGap]
        add     eax,[uPillIcon]
        add     eax,[uPillGap]
        add     eax,[uGearD]
        add     eax,[uGearPad]
        mov     [pw],eax
        mov     ecx,[scrW]
        sub     ecx,[uSafe]
        sub     ecx,eax
        mov     [px],ecx
        mov     eax,[uPillH]
        shr     eax,1
        stdcall fill_rr,[px],[uSafe],[pw],[uPillH],eax,C_PILL
        mov     eax,[uPillH]
        shr     eax,1
        stdcall stroke_rr,[px],[uSafe],[pw],[uPillH],eax,C_GLASSLINE,[uLine]
        ; date
        mov     eax,[px]
        add     eax,[uPillPadL]
        mov     [x],eax
        mov     ecx,[dw_]
        add     ecx,4
        stdcall draw_text,dateBuf,[fDate],[x],[uSafe],ecx,[uPillH],AlignNear,C_MUTED
        ; time
        mov     eax,[x]
        add     eax,[dw_]
        add     eax,[uPillGap]
        mov     [x],eax
        mov     ecx,[tw]
        add     ecx,4
        stdcall draw_text,timeBuf,[fTime],[x],[uSafe],ecx,[uPillH],AlignNear,C_FG
        ; network
        mov     eax,[x]
        add     eax,[tw]
        add     eax,[uPillGap]
        mov     [x],eax
        mov     esi,g_offline
        mov     edi,C_MUTED
        cmp     [netState],NET_NONE
        je      @f
        mov     edi,C_FG
        mov     esi,g_net
        cmp     [netState],NET_WIFI
        je      @f
        mov     esi,g_wired
@@:     stdcall draw_glyph,esi,[x],[uSafe],[uPillIcon],[uPillH],edi
        ; gear button
        mov     eax,[px]
        add     eax,[pw]
        sub     eax,[uGearPad]
        sub     eax,[uGearD]
        mov     [gx],eax
        mov     eax,[uPillH]
        sub     eax,[uGearD]
        sar     eax,1
        add     eax,[uSafe]
        mov     [gy],eax
        mov     eax,[gx]
        mov     [gearRect.left],eax
        add     eax,[uGearD]
        mov     [gearRect.right],eax
        mov     eax,[gy]
        mov     [gearRect.top],eax
        add     eax,[uGearD]
        mov     [gearRect.bottom],eax
        cmp     [mode],MODE_HOME
        jne     .glyph
        mov     eax,[tileCount]
        cmp     eax,[focus]
        jne     .glyph
        invoke  GdipSetSolidFillColor,[gBrush],38FFFFFFh
        invoke  GdipFillEllipseI,[gG],[gBrush],[gx],[gy],[uGearD],[uGearD]
        mov     eax,[uGearD]
        shr     eax,1
        stdcall stroke_rr,[gx],[gy],[uGearD],[uGearD],eax,C_WHITE,[uGearRing]
.glyph: stdcall draw_glyph,g_gear,[gx],[gy],[uGearD],[uGearD],C_FG
        ret
endp

; ---- settings sheet
; which rows exist depends on the wallpaper source
proc sheet_layout uses ebx esi edi
        xor     ebx,ebx                         ; ebx = count
        mov     esi,sheetOrder
.n:     lodsd
        test    eax,eax
        jz      .geo
        cmp     eax,IT_PICK
        jne     @f
        cmp     [wpMode],WP_BING
        je      .n
@@:     cmp     eax,IT_INT
        je      .needRot
        cmp     eax,IT_NEXT
        jne     .add
.needRot:
        cmp     [wpMode],WP_FILE
        je      .n
.add:   mov     [items+ebx*4],eax
        inc     ebx
        jmp     .n
.geo:   mov     [itemCount],ebx
        ; geometry (x relative to the sheet)
        mov     edi,[uSafe]
        add     edi,[uTitleH]                   ; edi = y cursor
        xor     ebx,ebx
        xor     esi,esi                         ; esi = power button column
.g:     cmp     ebx,[itemCount]
        jae     .done
        mov     eax,[items+ebx*4]
        mov     [itHdr+ebx*4],0
        cmp     eax,IT_SRC
        je      .hdr
        cmp     eax,IT_TILES
        je      .hdr
        cmp     eax,IT_AUTO
        je      .hdr
        cmp     eax,IT_SLEEP
        jne     .row
.hdr:   mov     [itHdr+ebx*4],edi
        add     edi,[uHdrH]
.row:   cmp     eax,IT_SLEEP
        jae     .btn
        mov     [itX+ebx*4],0
        mov     [itY+ebx*4],edi
        mov     ecx,[uSheetW]
        mov     [itW+ebx*4],ecx
        mov     ecx,[uRowH]
        mov     [itH+ebx*4],ecx
        add     edi,ecx
        jmp     .nx
.btn:   mov     eax,[uBtnW]
        add     eax,[uBtnGap]
        imul    eax,esi
        add     eax,[uRowPad]
        mov     [itX+ebx*4],eax
        mov     eax,edi
        add     eax,[uBtnGap]
        mov     [itY+ebx*4],eax
        mov     eax,[uBtnW]
        mov     [itW+ebx*4],eax
        mov     eax,[uBtnH]
        mov     [itH+ebx*4],eax
        inc     esi
.nx:    inc     ebx
        jmp     .g
.done:  ret
endp

proc draw_sheet uses ebx esi edi
        locals
          sx  dd ?
          x   dd ?
          y   dd ?
          w   dd ?
          h   dd ?
          foc dd ?
        endl
        stdcall ease,[sheetProg]
        mov     esi,eax
        ; dim the home screen
        mov     eax,esi
        imul    eax,128
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        shl     eax,24
        stdcall fill_rect,0,0,[scrW],[scrH],eax
        ; slide in from the right
        mov     eax,[uSheetW]
        imul    eax,esi
        xor     edx,edx
        mov     ecx,1000
        div     ecx
        mov     ecx,[scrW]
        sub     ecx,eax
        mov     [sx],ecx
        stdcall fill_rect,[sx],0,[uSheetW],[scrH],C_SHEET
        mov     eax,[sx]
        add     eax,[uRowPad]
        mov     ecx,[uSheetW]
        sub     ecx,[uRowPad]
        sub     ecx,[uRowPad]
        mov     [w],ecx
        stdcall draw_text,s_settings,[fTitle],eax,[uSafe],ecx,[uTitleH],AlignNear,C_FG

        xor     ebx,ebx
.it:    cmp     ebx,[itemCount]
        jae     .done
        mov     edi,[items+ebx*4]
        ; group header
        mov     eax,[itHdr+ebx*4]
        test    eax,eax
        jz      .noh
        mov     ecx,s_gWall
        cmp     edi,IT_SRC
        je      @f
        mov     ecx,s_gTiles
        cmp     edi,IT_TILES
        je      @f
        mov     ecx,s_gSystem
        cmp     edi,IT_AUTO
        je      @f
        mov     ecx,s_gPower
@@:     mov     edx,[sx]
        add     edx,[uRowPad]
        stdcall draw_text,ecx,[fGroup],edx,eax,[w],[uHdrH],AlignNear,C_MUTED
.noh:   mov     eax,[sx]
        add     eax,[itX+ebx*4]
        mov     [x],eax
        mov     eax,[itY+ebx*4]
        mov     [y],eax
        mov     eax,[itH+ebx*4]
        mov     [h],eax
        xor     eax,eax
        cmp     [mode],MODE_SHEET
        jne     @f
        cmp     ebx,[focus]
        jne     @f
        inc     eax
@@:     mov     [foc],eax
        cmp     edi,IT_SLEEP
        jae     .button

        ; ---- regular row
        cmp     [foc],0
        je      @f
        stdcall fill_rect,[x],[y],[uSheetW],[h],1FFFFFFFh
        stdcall fill_rect,[x],[y],[uBar],[h],C_ACCENT
@@:     mov     ecx,[itemLabels+edi*4-4]
        cmp     edi,IT_PICK
        jne     @f
        cmp     [wpMode],WP_FOLDER
        jne     @f
        mov     ecx,s_pickDir
@@:     mov     eax,[x]
        add     eax,[uRowPad]
        stdcall draw_text,ecx,[fRow],eax,[y],[w],[h],AlignNear,C_FG
        cmp     edi,IT_SRC
        je      .selSrc
        cmp     edi,IT_INT
        je      .selInt
        cmp     edi,IT_AUTO
        je      .toggle
        cmp     edi,IT_KEY
        je      .keyVal
        cmp     edi,IT_UPDATE
        je      .verVal
        cmp     edi,IT_ADBLOCK
        jne     .next
        call    adblock_state
        mov     ecx,s_adOff
        test    eax,eax
        jz      @f
        mov     ecx,s_adOn
@@:     invoke  lstrcpy,selBuf,ecx
        jmp     .selDraw
.verVal:
        cinvoke wsprintf,selBuf,s_fmtVer,appVer
        jmp     .selDraw
.keyVal:
        mov     eax,s_keyPress
        cmp     [keyLearn],0
        jne     .val
        call    key_name
        mov     eax,keyName
.val:   invoke  lstrcpy,selBuf,eax
        jmp     .selDraw
.selSrc:
        mov     eax,[wpMode]
        mov     eax,[s_srcNames+eax*4]
        jmp     .sel
.selInt:
        mov     eax,[wpIntIdx]
        mov     eax,[s_intNames+eax*4]
.sel:   cinvoke wsprintf,selBuf,s_fmtSel,eax
.selDraw:
        mov     ecx,C_MUTED
        cmp     [foc],0
        je      @f
        mov     ecx,C_FG
@@:     mov     eax,[x]
        add     eax,[uRowPad]
        stdcall draw_text,selBuf,[fRow],eax,[y],[w],[h],AlignFar,ecx
        jmp     .next
.toggle:
        mov     eax,[x]
        add     eax,[uSheetW]
        sub     eax,[uRowPad]
        sub     eax,[uToggleW]
        mov     esi,eax                         ; track x
        mov     ecx,[h]
        sub     ecx,[uToggleH]
        sar     ecx,1
        add     ecx,[y]
        mov     edi,ecx                         ; track y
        mov     edx,C_TRACKOFF
        cmp     [autoOn],0
        je      @f
        mov     edx,C_ACCENT
@@:     mov     eax,[uToggleH]
        shr     eax,1
        stdcall fill_rr,esi,edi,[uToggleW],[uToggleH],eax,edx
        mov     eax,[uToggleH]
        sub     eax,[uKnob]
        shr     eax,1                           ; knob inset
        add     edi,eax
        add     esi,eax
        cmp     [autoOn],0
        je      @f
        add     esi,[uToggleW]
        sub     esi,[uToggleH]
@@:     invoke  GdipSetSolidFillColor,[gBrush],C_WHITE
        invoke  GdipFillEllipseI,[gG],[gBrush],esi,edi,[uKnob],[uKnob]
        jmp     .next

.button:
        mov     eax,14FFFFFFh
        cmp     [foc],0
        je      @f
        mov     eax,29FFFFFFh
@@:     stdcall fill_rr,[x],[y],[uBtnW],[h],[uBtnR],eax
        cmp     edi,IT_SLEEP
        je      @f
        stdcall stroke_rr,[x],[y],[uBtnW],[h],[uBtnR],C_DANGER,[uDanger]
@@:     cmp     [foc],0
        je      @f
        stdcall focus_ring,[x],[y],[uBtnW],[h],[uBtnR],C_WHITE
@@:     stdcall draw_text,[itemLabels+edi*4-4],[fBtn],[x],[y],[uBtnW],[h],AlignCenter,C_FG
.next:  inc     ebx
        jmp     .it
.done:  ret
endp

; ring uRingGap outside a rounded rect
proc focus_ring uses esi edi, x,y,w,h,r,color
        mov     esi,[uRingGap]
        mov     eax,[uRing]
        shr     eax,1
        add     esi,eax
        mov     eax,[x]
        sub     eax,esi
        mov     ecx,[y]
        sub     ecx,esi
        mov     edx,[w]
        lea     edx,[edx+esi*2]
        mov     edi,[h]
        lea     edi,[edi+esi*2]
        push    [uRing]
        push    [color]
        push    [r]
        add     [esp],esi
        stdcall stroke_rr,eax,ecx,edx,edi
        ret
endp

proc draw_confirm uses ebx esi edi
        locals
          cx_ dd ?
          cy_ dd ?
          bx_ dd ?
          by_ dd ?
        endl
        stdcall fill_rect,0,0,[scrW],[scrH],80000000h
        mov     eax,[scrW]
        sub     eax,[uCardW]
        sar     eax,1
        mov     [cx_],eax
        mov     eax,[scrH]
        sub     eax,[uCardH]
        sar     eax,1
        mov     [cy_],eax
        stdcall fill_rr,[cx_],[cy_],[uCardW],[uCardH],[uCardR],C_SHEET
        mov     esi,s_qOff
        cmp     [confirmItem],IT_REBOOT
        jne     @f
        mov     esi,s_qReboot
@@:     mov     eax,[cx_]
        mov     [cardRect.left],eax
        add     eax,[uCardW]
        mov     [cardRect.right],eax
        mov     eax,[cy_]
        mov     [cardRect.top],eax
        add     eax,[uCardH]
        mov     [cardRect.bottom],eax
        mov     eax,[cy_]
        add     eax,[uCardPad]
        stdcall draw_text,esi,[fConfirm],[cx_],eax,[uCardW],[uBtnH],AlignCenter,C_FG
        ; buttons: No (left, default), Yes (right, danger outline)
        mov     eax,[uCBtnW]
        shl     eax,1
        add     eax,[uBtnGap]
        mov     ecx,[uCardW]
        sub     ecx,eax
        sar     ecx,1
        add     ecx,[cx_]
        mov     [bx_],ecx
        mov     eax,[cy_]
        add     eax,[uCardH]
        sub     eax,[uCardPad]
        sub     eax,[uBtnH]
        mov     [by_],eax
        xor     ebx,ebx
.b:     mov     esi,[bx_]
        mov     eax,[uCBtnW]
        add     eax,[uBtnGap]
        imul    eax,ebx
        add     esi,eax
        mov     edi,btnNoRect
        test    ebx,ebx
        jz      @f
        mov     edi,btnYesRect
@@:     mov     [edi+RECT.left],esi
        mov     eax,esi
        add     eax,[uCBtnW]
        mov     [edi+RECT.right],eax
        mov     eax,[by_]
        mov     [edi+RECT.top],eax
        add     eax,[uBtnH]
        mov     [edi+RECT.bottom],eax
        mov     eax,14FFFFFFh
        cmp     ebx,[focus]
        jne     @f
        mov     eax,29FFFFFFh
@@:     stdcall fill_rr,esi,[by_],[uCBtnW],[uBtnH],[uBtnR],eax
        test    ebx,ebx
        jz      @f
        stdcall stroke_rr,esi,[by_],[uCBtnW],[uBtnH],[uBtnR],C_DANGER,[uDanger]
@@:     cmp     ebx,[focus]
        jne     @f
        stdcall focus_ring,esi,[by_],[uCBtnW],[uBtnH],[uBtnR],C_WHITE
@@:     mov     eax,s_no
        test    ebx,ebx
        jz      @f
        mov     eax,s_yes
@@:     stdcall draw_text,eax,[fBtn],esi,[by_],[uCBtnW],[uBtnH],AlignCenter,C_FG
        inc     ebx
        cmp     ebx,2
        jb      .b
        ret
endp

; ---- big arrow cursor drawn with GDI+ at 64u (white, black outline, soft shadow)
proc make_cursor uses ebx esi edi
        locals
          bmp dd ?
          g   dd ?
          pen dd ?
          hic dd ?
          ii  ICONINFO
        endl
        stdcall U,64
        mov     ebx,eax                         ; ebx = cursor size
        lea     eax,[bmp]
        invoke  GdipCreateBitmapFromScan0,ebx,ebx,0,PixFmt32ARGB,0,eax
        lea     eax,[g]
        invoke  GdipGetImageGraphicsContext,[bmp],eax
        invoke  GdipSetSmoothingMode,[g],SmoothingAntiAlias
        invoke  GdipGraphicsClear,[g],0
        ; shadow: polygon shifted by 4/128
        mov     eax,ebx
        shr     eax,5
        stdcall arrow_points,ebx,eax
        invoke  GdipSetSolidFillColor,[gBrush],50000000h
        invoke  GdipFillPolygonI,[g],[gBrush],pts,7,0
        stdcall arrow_points,ebx,0
        invoke  GdipSetSolidFillColor,[gBrush],C_WHITE
        invoke  GdipFillPolygonI,[g],[gBrush],pts,7,0
        mov     eax,ebx
        imul    eax,5
        shr     eax,7
        jnz     @f
        inc     eax
@@:     i2f     tmpF,eax
        lea     eax,[pen]
        invoke  GdipCreatePen1,0FF000000h,[tmpF],UnitPixel,eax
        invoke  GdipSetPenLineJoin,[pen],LineJoinRound
        invoke  GdipDrawPolygonI,[g],[pen],pts,7
        invoke  GdipDeletePen,[pen]
        invoke  GdipDeleteGraphics,[g]
        lea     eax,[hic]
        invoke  GdipCreateHICONFromBitmap,[bmp],eax
        invoke  GdipDisposeImage,[bmp]
        lea     esi,[ii]
        invoke  GetIconInfo,[hic],esi
        mov     [ii.fIcon],0
        mov     eax,[pts]                       ; hotspot = arrow tip
        mov     [ii.xHotspot],eax
        mov     eax,[pts+4]
        mov     [ii.yHotspot],eax
        invoke  CreateIconIndirect,esi
        mov     [hCursor],eax
        invoke  DeleteObject,[ii.hbmMask]
        invoke  DeleteObject,[ii.hbmColor]
        invoke  DestroyIcon,[hic]
        ret
endp

; classic arrow on a 128 grid scaled to size, plus an offset
proc arrow_points uses ebx esi edi, size,off
        mov     esi,arrowGrid
        mov     edi,pts
        mov     ebx,14
.p:     lodsd
        imul    eax,[size]
        shr     eax,7
        add     eax,[off]
        stosd
        dec     ebx
        jnz     .p
        ret
endp
