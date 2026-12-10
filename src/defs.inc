; structures missing from fasm's headers (must precede code: locals use them)

struct SURF
  hdc  dd ?
  hbm  dd ?
  bits dd ?
ends

struct ICONINFO
  fIcon    dd ?
  xHotspot dd ?
  yHotspot dd ?
  hbmMask  dd ?
  hbmColor dd ?
ends

struct WIN32_FILE_ATTRIBUTE_DATA
  dwFileAttributes dd ?
  ftCreationTime   FILETIME
  ftLastAccessTime FILETIME
  ftLastWriteTime  FILETIME
  nFileSizeHigh    dd ?
  nFileSizeLow     dd ?
ends

struct TOKEN_PRIVS                              ; TOKEN_PRIVILEGES with one entry
  count dd ?
  luid  dq ?
  attr  dd ?
ends

; constants missing from fasm's equates
ERROR_ALREADY_EXISTS      = 183
EWX_REBOOT_               = 2
EWX_FORCEIFHUNG_          = 10h
TOKEN_ADJUST_PRIVILEGES_  = 20h
TOKEN_QUERY_              = 8
SE_PRIVILEGE_ENABLED_     = 2
MOVEFILE_REPLACE_EXISTING_ = 1
LOCALE_USER_DEFAULT       = 400h
