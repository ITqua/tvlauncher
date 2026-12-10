; tile editor dialog template (dialog units; Segoe UI 12 pt, scaled by Windows per DPI)

  dialog dlg_tiles,'Плитки',0,0,360,176,WS_CAPTION+WS_POPUP+WS_SYSMENU+DS_MODALFRAME+DS_CENTER,,,'Segoe UI',12
    dialogitem 'LISTBOX','',IDC_LIST,8,8,104,132,WS_VISIBLE+WS_BORDER+WS_VSCROLL+WS_TABSTOP+LBS_NOTIFY
    dialogitem 'BUTTON','▲',IDC_UP,116,8,18,16,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','▼',IDC_DOWN,116,28,18,16,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','+ Додати',IDC_ADD,8,146,50,18,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','Видалити',IDC_DEL,62,146,50,18,WS_VISIBLE+WS_TABSTOP

    dialogitem 'STATIC','Назва',-1,142,10,50,10,WS_VISIBLE
    dialogitem 'EDIT','',IDC_NAME,196,8,156,14,WS_VISIBLE+WS_BORDER+WS_TABSTOP+ES_AUTOHSCROLL
    dialogitem 'STATIC','Команда',-1,142,30,50,10,WS_VISIBLE
    dialogitem 'EDIT','',IDC_CMD,196,28,110,14,WS_VISIBLE+WS_BORDER+WS_TABSTOP+ES_AUTOHSCROLL
    dialogitem 'BUTTON','Огляд…',IDC_BRCMD,310,27,42,16,WS_VISIBLE+WS_TABSTOP
    dialogitem 'STATIC','Аргументи',-1,142,50,50,10,WS_VISIBLE
    dialogitem 'EDIT','',IDC_ARGS,196,48,156,14,WS_VISIBLE+WS_BORDER+WS_TABSTOP+ES_AUTOHSCROLL
    dialogitem 'STATIC','Іконка',-1,142,70,50,10,WS_VISIBLE
    dialogitem 'EDIT','',IDC_ICON,196,68,110,14,WS_VISIBLE+WS_BORDER+WS_TABSTOP+ES_AUTOHSCROLL
    dialogitem 'BUTTON','Огляд…',IDC_BRICON,310,67,42,16,WS_VISIBLE+WS_TABSTOP
    dialogitem 'STATIC','Команда: exe, посилання або shell:AppsFolder\…  Іконка: PNG/ICO/JPG, порожньо = іконка програми.',-1,142,88,210,24,WS_VISIBLE
    ; quick add: tile + install when the app is missing (order = quickApps)
    dialogitem 'STATIC','Додати й встановити:',-1,142,114,210,10,WS_VISIBLE
    dialogitem 'BUTTON','Netflix',IDC_Q1,142,126,40,18,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','Ex-Fs',IDC_Q2,184,126,40,18,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','YouTube',IDC_Q3,226,126,40,18,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','Chrome',IDC_Q4,268,126,40,18,WS_VISIBLE+WS_TABSTOP
    dialogitem 'BUTTON','Moonlight',IDC_Q5,310,126,42,18,WS_VISIBLE+WS_TABSTOP

    dialogitem 'BUTTON','OK',IDOK,246,150,50,18,WS_VISIBLE+WS_TABSTOP+BS_DEFPUSHBUTTON
    dialogitem 'BUTTON','Скасувати',IDCANCEL,302,150,50,18,WS_VISIBLE+WS_TABSTOP
  enddialog
