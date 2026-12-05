# Подтверждение проекции и gameplay admission — 2026-10-31

Исследован тот же Shipping EXE Steam Build23452483, SHA-256 B9CCB018C5685FD35B31CAA819CFC74E6264ED8CCE9B63C4179CDAA71120F38E. Измерения read-only в PID20636 после сообщения пользователя «живой солдат в матче». Команда повторного наблюдения из корня: `python scripts/inspect_projection.py --pid 20636`. Используются ctypes ReadProcessMemory, хэш исходного EXE и уже квалифицированный profile; игра не вызывается/не модифицируется.

## Фактическая цепочка

Reflection `LocalPlayer.AspectRatioAxisConstraint`: offset184/0xb8, ByteProperty1. Runtime значение **0**, то есть MaintainYFOV. FPVLocalPlayer наследует LocalPlayer. POV.FOV79.99999237060547, AspectRatio1.3331547975540161; constrain flag false; native optional override flag at0x64=0; legacy Y storage value0. Нулевые OffCenterProjectionOffset; ортографическая камера в этом наблюдении не использовалась.

Disassembly загруженного EXE, не аналогия с другой игрой:

- reflected PlayerController.ProjectWorldLocationToScreen exec RVA0x4149d30 вызывает native0x3d25ae0;
- native получает LocalPlayer, вызывает его vtable+0x368 (фактический GetProjectionData);
- в GetProjectionData инструкция RVA0x3ee6601 читает LocalPlayer+0xb8; RVA0x3ee6616 вызывает0x3a9c9e0;
- 0x3a9c9e0 → 0x3a9ca60; этот код при unconstrained view читает optional override set+0x64 / value+0x60, выбирает axis1 или axis2+wide как X;
- Y-ветка0x3a9cd45..0x3a9cd78 читает view.AspectRatio+0x5c, проверяет legacy flag, вычисляет atan(tan(FOV*halfRadians)/AspectRatio); затем матрица получает одинаковый масштаб физических пикселей по X/Y;
- legacy storage pointer RVA **0xa1c7a18** получен непосредственно из RIP-relative operand этой ветки, значение указателя/байта проверено чтением; это версионная зависимость, не универсальный UE адрес;
- offcenter ветка0x3a9ce74..0x3a9cf1a использует offsets0x7e0/0x7e8 и коэффициенты -0.5,2,0.5, установленные чтением literal pool. Оба NDC offset отрицательны; переворот screen Y учитывается в core.project.

Старый код всегда использовал width/(2*tan(FOV/2)). Для текущего unconstrained Y случая игра использует height*sourceAspect/(2*tan(FOV/2)), около **0.75** старого масштаба при viewport2560×1440. Ошибка масштаба меняет привязку к миру при наклонах/поворотах камеры; исправлять её постоянным сдвигом нельзя. В 0.2.1 общий projection_focal_pixels используется и проектором Aeris, и визуальным кольцом FOV.

Семантика перечисления также сверена с [официальным EAspectRatioAxisConstraint](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/EAspectRatioAxisConstraint). Доказательство использования здесь — инструкции и реальные данные исследованной игры, а не эта документация.

## Сеанс

В матче наблюдались CoastalSettlementMap, BP_PlayerController_C, управляемый BP_Character_MMC_C, BP_TDMGameState_C → BP_ScoreGameState_C → BP_GameState_C → FPVGameState → GameStateBase. Reflection GameStateBase.bReplicatedHasBegunPlay offset720/0x2d0 BoolProperty с byte mask255. В 0.2.1 оно читается только после квалификации GameState; дополнительно требуются квалифицированный игровой controller, команда и живой собственный персонаж. Наличие World/Camera само по себе больше не допускает ESP/FOV/записи агента. Позже read-only runtime обнаружил фактический FrontendMap/BP_FrontendPlayerController_C, pawn null, GameStateBase: camera оставалась валидной, но новый admission дал gameplay=false. Дополнительно есть отдельный fixture с валидной камерой и без gameplay admission. Визуальное отсутствие кольца на экране автоматически не заявляется.

Новые поля используются camera_data, projection_focal_pixels, gameplay_session_active и bridge.command. Несовместимая версия отсекается SHA-256 до готовности адаптера; невалидная enum/камера блокирует чтение. Гипотеза полного исправления показанного смещения требует проверки пользователем на сборке0.2.1; никаких успешных игровых наблюдений этой сборке автоматически не присвоено.

Дополнительная reflection-проверка UStruct.PropertiesSize (+0x58): LocalPlayer688 байт, GameStateBase768 байт; size GameStateBase исправлен по фактическому чтению. Runtime обращается к доказанным field offsets, не использует эту metadata size для RPM.
