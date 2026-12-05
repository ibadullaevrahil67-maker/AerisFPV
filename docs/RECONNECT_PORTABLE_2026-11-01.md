# Переподключение после краша и ZIP для друга —2026-11-01

Пользователь попросил подключить программу после краша игры и дать файл для друга.
Рабочее дерево в начале чистое; игровой код/EXE не менялись.

## Переподключение

CIM подтвердил AerisPID21692 с `--pid 25940 --verbose`; игра уже имела PID27972.
Последний снимок старого приложения game_not_found/pid0. Это подтверждённая
причина отсутствия подключения; причина самого краша этим не установлена.

`Start-Process -FilePath dist\AerisFPV-0.2.9-887446532c83\AerisFPV.exe -ArgumentList @('--probe','3','--root','build\reconnect-auto-probe') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru -Wait`
exit0: автоматический поиск нашёл27972,107valid/1invalid,ready/21functions,
Role2remote. На пробе пользователь управлял не обычным солдатом:
reason controlled_soldier_unavailable; это не ошибка поиска PID.

`python work\reconnect_after_game_exit.py` первый раз exit1: временный helper
открыл handle только с SYNCHRONIZE и не смог прочитать exit code старой игры.
Никаких действий shutdown не произошло. После исправления access mask на
QUERY_LIMITED_INFORMATION|SYNCHRONIZE тот же вызов exit0: завершение старой игры
подтверждено, путь/EXE hash/адрес частного lifecycle endpoint старого Aeris
проверены, программа штатно закрылась через собственный WM_APP IPC.
Принудительного kill, GUI automation и игровых вводов не было.

`Start-Process -FilePath dist\AerisFPV-0.2.9-887446532c83\AerisFPV.exe -ArgumentList @('--verbose') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru`
запустил AerisPID29640 без фиксированного --pid. CIM подтвердил именно этот путь
и командную строку; других обычных Aeris не осталось. Снимок12:43:12.485UTC
ready/reason empty/PID27972/21functions,renderer7964presented/device_errors0;
agent/script/renderer/attach errors0 с последнего startup. Следующий краш игры
специально не воспроизводился: подтверждён нынешний auto-discovery запуск,
дальнейшее автоматическое переоткрытие предусмотрено существующим reader.

## Передаваемый ZIP

`dist/AerisFPV-0.2.9-887446532c83-portable.zip`,36669316bytes,
SHA256 C9F9FB9E0BC7A80AA99B84CE63442F4F1CE43A6D8CD48D2F9E1E1CFB074C2CD5.
Внутри папка AerisFPV с шестью файлами: EXE,START_HERE_RU.txt,build-manifest.json,
THIRD_PARTY_NOTICES.md,frida-COPYING,nlohmann-LICENSE.MIT. Текст запуска —
docs/PORTABLE_QUICKSTART_RU.txt. Пользовательские настройки, журналы, PDB и сырые
исследования не включены. Программа та же887446532c83,source
887446532c8369602cbfb21fffc19fb68cd7dcc8,EXE SHA256
1186C2DF39EDBDCF24D0C1CD2E3DDE7942C5A89099AAA0F886A0F9BF194DEDCB.

Python ZipFile.testzip() проверил CRC всех записей; набор файлов и SHA256 EXE
в ZIP совпали с исходным manifest. EXE реально извлечён в build/portable-share-smoke.
`Start-Process -FilePath build\portable-share-smoke\AerisFPV.exe -ArgumentList @('--probe','1','--no-connect','--root','build\portable-share-smoke\state') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru -Wait`
exit0. Это startup распакованного EXE на текущем компьютере, не проверка на ПК друга.
MSVC dumpbin `/dependents` реально выполнен для release EXE:21 системная Windows
DLL, дополнительных DLL из папки сборки не требуется.

Игровой код и бинарник не изменены, полная сборка/CTest заново в этой операции
не запускались; прежние результаты не выдаются за новые. Данные текущих проверок:
docs/evidence/reconnect-portable-20261101.json.
