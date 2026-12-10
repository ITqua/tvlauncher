; ---------------------------------------------------------------- tables and state (part of the .data section)

align 4
; metric = design px at 1080p, scaled by U() in metrics_init
metricTable dd uSafe,54, uTile,200, uTileR,32, uGap,32, uPad,32, uShelfR,48, uIcon,96, uIconUp,16
            dd uRing,4, uRingGap,4, uShadowY,12, uShadowStep,6, uLine,1, uTopScrim,200
            dd uPillH,96, uPillPadL,44, uPillGap,32, uPillIcon,40, uGearD,80, uGearPad,8, uGearRing,3
            dd uSheetW,640, uRowH,56, uRowPad,40, uHdrH,48, uTitleH,88, uBar,6
            dd uToggleW,72, uToggleH,40, uKnob,32, uBtnW,176, uBtnH,72, uBtnGap,16, uBtnR,16, uDanger,2
            dd uCardW,640, uCardH,300, uCardR,28, uCardPad,48, uCBtnW,240
            dd 0
; font = variable, family, design px
fontTable   dd fTime,fnSemi,46, fDate,fnUI,34, fName,fnSemi,24, fLetter,fnSemi,96
            dd fRow,fnUI,30, fGroup,fnSemi,22, fTitle,fnSemi,40, fBtn,fnUI,26, fConfirm,fnUI,36
            dd 0

shadowAlpha dd 31,20,10                         ; 12 / 8 / 4 % for shadow layers 1..3
itemLabels  dd s_src,s_pickFile,s_interval,s_next,s_tiles,s_auto,s_config,s_exit,s_key,s_adblock,s_update,s_sleep,s_reboot,s_off
sheetOrder  dd IT_SRC,IT_PICK,IT_INT,IT_NEXT,IT_TILES,IT_AUTO,IT_KEY,IT_ADBLOCK,IT_UPDATE,IT_CONFIG,IT_EXIT,IT_SLEEP,IT_REBOOT,IT_OFF,0
; arrow cursor polygon on a 128 grid (tip first = hotspot)
arrowGrid   dd 8,6, 8,98, 30,77, 47,112, 62,106, 45,71, 76,71

_fmtDate    du 'ddd, d MMM',0
_fmtTime    du 'HH:mm',0

uSafe       dd ?
uTile       dd ?
uTileR      dd ?
uGap        dd ?
uPad        dd ?
uShelfR     dd ?
uIcon       dd ?
uIconUp     dd ?
uRing       dd ?
uRingGap    dd ?
uShadowY    dd ?
uShadowStep dd ?
uLine       dd ?
uTopScrim   dd ?
uPillH      dd ?
uPillPadL   dd ?
uPillGap    dd ?
uPillIcon   dd ?
uGearD      dd ?
uGearPad    dd ?
uGearRing   dd ?
uSheetW     dd ?
uRowH       dd ?
uRowPad     dd ?
uHdrH       dd ?
uTitleH     dd ?
uBar        dd ?
uToggleW    dd ?
uToggleH    dd ?
uKnob       dd ?
uBtnW       dd ?
uBtnH       dd ?
uBtnGap     dd ?
uBtnR       dd ?
uDanger     dd ?
uCardW      dd ?
uCardH      dd ?
uCardR      dd ?
uCardPad    dd ?
uCBtnW      dd ?

fTime       dd ?
fDate       dd ?
famIcons    dd ?
fName       dd ?
fLetter     dd ?
fRow        dd ?
fGroup      dd ?
fTitle      dd ?
fBtn        dd ?
fConfirm    dd ?

gG          dd ?
gBrush      dd ?
gPath       dd ?
gFmt        dd ?
back        SURF
base        SURF
next        SURF
bmi         BITMAPINFOHEADER

cols        dd ?
rows        dd ?
shelfX      dd ?
shelfY      dd ?
shelfW      dd ?
shelfH      dd ?

; config
wpMode      dd ?
wpInterval  dd ?
wpIntIdx    dd ?
lastBing    dd ?
iniStamp    FILETIME
bingBusy    dd ?
prevWall    rw 1024

letter      rw 2
dateBuf     rw 64
timeBuf     rw 32
selBuf      rw 64
exeDir      rw MAX_PATH
iniPath     rw MAX_PATH
wallDir     rw MAX_PATH
curWall     rw 1024
wpFile      rw MAX_PATH
wpFolder    rw MAX_PATH
shotPath    rw MAX_PATH
pathBuf     rw 1024
pathBuf2    rw 1024
sectBuf     rw 16
numBuf      rw 16

ofn         OPENFILENAME
fd          WIN32_FIND_DATA
fad         WIN32_FILE_ATTRIBUTE_DATA
myTid       dd ?
fgTid       dd ?
adaptLen    dd ?
edCount     dd ?
edSel       dd ?
edDlg       dd ?
edLoading   dd ?
clsBuf      rw 64
scanNewest  rw MAX_PATH
scanOldest  rw MAX_PATH
bingNew     rw 1024
bingUrl     rw 1024
bingApi     rw 128
bingPath    rw 1024
bingPart    rw 1024
bingTok     rb 512
bingJson    rb BING_JSON_MAX
adaptBuf    rb ADAPT_MAX
edTiles     rb TD_SIZE*MAXT
adPending   dd ?
adLock      dd ?                                ; read lock on the elevated script, closed after adLockSecs
adLockSecs  dd ?
psExe       rw MAX_PATH                                ; first start: ask for the ad-blocking UAC once the window is up
instProc    dd ?                                ; winget console of the latest quick-add install, 0 = none
stInfo      STARTUPINFO
prInfo      PROCESS_INFORMATION
