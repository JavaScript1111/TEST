# Сторонние компоненты / Third-party notices

Игра «Cubic Battle 4» содержит перечисленные ниже сторонние компоненты. Они
распространяются на условиях собственных лицензий, которые имеют приоритет над
лицензией проекта в части этих компонентов. / The game bundles the components
below. Each one keeps its own license, which prevails over the project license
for that component.

## 1. stb_image

- Файл: `third_party/stb_image.h`
- Автор: Sean Barrett и участники проекта stb
- Лицензия: public domain (или MIT на выбор пользователя)
- Назначение: декодирование PNG-текстур и иконок

## 2. Monocypher

- Файлы: `third_party/monocypher.c`, `third_party/monocypher.h`
- Версия: 4.0.2
- Лицензия: dual license, BSD-2-Clause или CC0-1.0 (полный текст:
  `third_party/MONOCYPHER_LICENSE.md`)
- Назначение: XChaCha20-Poly1305 для аутентифицированного шифрования встроенных
  игровых ресурсов при сборке и расшифрования в памяти при запуске

## 3. Шрифт Comic Relief

- Файлы: `assets/fonts/ComicRelief-Regular.ttf`, `ComicRelief-OFL.txt`,
  `ComicRelief-FONTLOG.txt`
- Лицензия: SIL Open Font License 1.1 (полный текст лежит рядом со шрифтом)
- Назначение: текст интерфейса игры при обычной теме
- Условия OFL соблюдены: шрифт не продаётся отдельно, имя файла шрифта не
  изменено, лицензия поставляется вместе со шрифтом

## 4. Шрифт Sorbonne Zirkular

- Файлы: `assets/fonts/SorbonneZirkular.ttf`,
  `assets/fonts/SorbonneZirkular-LICENSE.txt`
- Автор: Александра Леопольдовна Гофманн (`Gophmann A.L.`, `gophmann@mail.ru`),
  цифровая версия исторического образца H. Berthold Schriftgiesserei und
  Messinglinienfabrik (*Handprobe*, 1907):
  `Copyright (c) 2026 by Gophmann A.L. All rights reserved.`
- Лицензия: бесплатно для личного / некоммерческого использования
  (`Free for personal / non-commercial use`; полный текст уведомления лежит
  рядом со шрифтом в `assets/fonts/SorbonneZirkular-LICENSE.txt`)
- Назначение: текст интерфейса игры при включённой новогодней теме

## 5. Музыка и звуки

- Файлы: `assets/audio/tracks/*.wav` (темы и диско-луп) и
  `assets/audio/sfx/*.wav` (короткие звуки)
- Автор: правообладатель проекта, `Дима Густенёв (Dimasi4ek229)` для
  синтезированных звуков; исключения - `assets/audio/tracks/Eclipse Of Two.wav`
  (автор и правообладатель **Дмитрий Густенёв**, `Dmitry Gustenev` в WAV-метаданных)
  и предоставленный пользователем `assets/audio/sfx/azum_meme_dash.wav`
  (авторство/права независимо не подтверждены)
- Как сделано: музыка и обычные эффекты синтезированы генераторами
  `tools/generate_music.py`, `tools/generate_disco_loops.py` и
  `tools/gen_ability_sounds.py`. Исключение - `assets/audio/sfx/azum_meme_dash.wav`,
  предоставленная пользователем запись; её правообладатель и разрешение на
  распространение не проверялись независимо
- Лицензия: для синтезированных проектных треков - проприетарная, та же, что
  у проекта (см. `LICENSE`). Предоставленная пользователем запись остаётся
  предметом прав её фактического правообладателя; разрешение независимо не проверялось.
- Уведомление об авторских правах встроено в каждый WAV-файл: чанк RIFF
  `LIST/INFO` с полями `IART`, `ICOP`, `ICMT` (см. `tools/audio_rights.py`),
  поэтому принадлежность файла видна даже вне игры
- Сторонних музыкальных произведений в проекте нет: трек «Disco Medusae»
  (Kevin MacLeod, CC BY 4.0) из основной ветки в этот набор не входит

## 6. Платформенные библиотеки

- Android NDK (libandroid, liblog, libEGL, libvulkan): условия Android NDK
- Java/Kotlin-код платформы: стандартная библиотека Android

## 7. Сервисы

- Google Firebase Realtime Database и Firebase Authentication используются как
  облачное хранилище и сервис входа; обработка данных описана в
  [privacy_policy.md](docs/legal/privacy_policy.md)

## Требования о нарушении прав

Если вы считаете, что какой-либо материал нарушает ваши права, напишите в
обращения проекта: github.com/andreibioazum-cell/C-Larp. Материал будет снят
после проверки.
