# UzTune — FL Studio uchun avtomatik pitch tuzatuvchi plugin (VST3)

Yozib olingan ovozni (vokal) avtomatik tahlil qiladi va uni siz tanlagan **tonallik + shkala** (masalan, *A minor*) notalariga tortadi. Newtone'ning "avtomatik tuzatish" rejimiga o'xshaydi, lekin real vaqtda ishlaydi: plugin'ni vokal trekiga qo'yasiz, ijro/render paytida ovoz shkalaga tushadi.

## Parametrlar

| Parametr | Vazifasi |
|---|---|
| **Key** | Qo'shiq tonalligi (C ... B) |
| **Scale** | Shkala: Major, Natural/Harmonic/Melodic Minor, Pentatonic, Blues, Dorian, Phrygian, Lydian, Mixolydian, Hijaz, Chromatic |
| **Retune speed** | 0 ms = darhol (robot ovozi, "T-Pain" effekti). 20–60 ms = tabiiy. 150+ ms = vibrato saqlanadi |
| **Amount** | Tuzatish ulushi (100% = to'liq) |
| **A4 pitch** | Asbob sozlanishi (odatda 440 Hz) |

Chap tomondagi ekranda: qaysi notaga tortilayotgani va xonanda necha sent chetga chiqqani ko'rinadi.

Plugin kechikishi ~16 ms. U FL Studio'ga xabar qilinadi (PDC), shuning uchun FL o'zi kompensatsiya qiladi.

## Plugin'ni yig'ish (build)

### A) Eng oson yo'l: GitHub Actions (kompyuteringizga hech narsa o'rnatmasdan)

1. github.com'da bepul akkaunt va yangi repo oching.
2. Shu papkadagi hamma fayllarni (`.github` papkasi bilan) repo'ga yuklang.
3. Repo'da **Actions** bo'limiga kiring. "Build UzTune" avtomatik ishga tushadi (~10 daqiqa).
4. Tugagach, ish ichida **Artifacts → UzTune-VST3-Windows** ni yuklab oling va zip'ni oching.

### B) O'z kompyuteringizda

Kerak: Visual Studio 2022 ("Desktop development with C++") va CMake.

```bat
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target UzTune_VST3
```

Tayyor fayl: `build\UzTune_artefacts\Release\VST3\UzTune.vst3`

## FL Studio'ga o'rnatish

1. `UzTune.vst3` **papkasini** (ichidagi `Contents` bilan) shu yerga ko'chiring:
   `C:\Program Files\Common Files\VST3\`
2. FL Studio'da **Options → Manage plugins → Find plugins** (skanerlash) bosing.
3. Mixer'da vokal treki slotiga UzTune'ni qo'ying (yoki plugin ro'yxatidan toping).
4. **Key** va **Scale**ni qo'shiq tonalligiga qo'ying. Vokal ijro etilganda ekranda nota ko'rinadi.

Maslahat: eng yaxshi natija uchun plugin'ni **bitta ovozli** (monofonik), toza vokalga qo'ying. Reverb/xorli yoki akkordli materialda ishlamaydi.

## Sinov (DSP testlari)

Ovoz mantig'i JUCE'siz alohida sinaladi:

```bash
g++ -O2 -std=c++17 tests/dsp_test.cpp -o dsp_test
./dsp_test          # 48 kHz
./dsp_test 44100
./dsp_test 96000
```

## Tuzilishi

```
Source/dsp/Yin.h              pitch aniqlash (YIN algoritmi)
Source/dsp/Scale.h            shkalalar va "eng yaqin ruxsat etilgan nota"
Source/dsp/PitchShifter.h     pitch siljitish (kechikish chizig'i, 1 davrni takrorlash/o'tkazish)
Source/dsp/AutoTuneEngine.h   hammasini bog'laydi
Source/PluginProcessor.*      JUCE plugin (parametrlar, host bilan aloqa)
Source/PluginEditor.*         oyna
tests/dsp_test.cpp            DSP testlari
```

## Cheklovlar

- Bu real vaqtli tuzatuvchi (Auto-Tune uslubi). Newtone'dagi kabi to'liq yozuvni oldindan tahlil qilib, notalarni piano-roll'da qo'lda tahrirlash **yo'q**.
- Faqat bitta ovoz (monofonik) va 12 ta teng bo'lingan ton (mikrotonlar, ya'ni maqom to'rtdan bir tonlari qo'llab-quvvatlanmaydi).
- Katta siljitishlarda (bir yarim tondan ortiq) formantlar siljiydi va ovoz sun'iyroq chiqadi. Tuzatish odatda bundan kichik.

## Litsenziya

Plugin JUCE (GPLv3 yoki tijoriy litsenziya) bilan yig'iladi. Faqat o'zingiz ishlatsangiz muammo yo'q. Tarqatmoqchi/sotmoqchi bo'lsangiz JUCE litsenziya shartlarini o'qing.
