# TV Launcher

Легкий повноекранний лаунчер для міні-ПК з Windows 10/11, підключеного до телевізора. Один exe (~70 КБ, FASM, чистий WinAPI): шпалери Bing на весь екран, полиця з плитками (Netflix, YouTube TV, Ex-Fs, Chrome, Moonlight), керування з пульта.

## Встановлення
1. Завантажте `tvlauncher.exe` з [Releases](https://github.com/ITqua/tvlauncher/releases/latest) в окрему папку (наприклад `C:\TV`).
2. Запустіть його. Під час першого запуску він створить `tvlauncher.ini`, картинки плиток і попросить UAC для блокування реклами.
3. Шестерня → «Автозапуск».

Оновлення: шестерня → «Оновити лаунчер».

## Збірка
`build.cmd` (потрібен [FASM 1.73](https://flatassembler.net/) для Windows; шлях задається в `build.cmd`). Специфікація: [docs/SPEC.md](docs/SPEC.md), дизайн: [docs/DESIGN.md](docs/DESIGN.md).

## Реліз
Збільшити `appVer` у `src/tvlauncher.asm`, зібрати, потім `gh release create vX.Y.Z tvlauncher.exe`. Тег має збігатися з `appVer`, бо оновлювач порівнює саме їх.
