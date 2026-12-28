# NBT CarPlay / Android Auto (Metsavend 3D HUD Fork)

[![Website](https://img.shields.io/badge/Website-nbt.metsavend.ee-1c69d4?style=for-the-badge&logo=googlechrome&logoColor=white)](https://nbt.metsavend.ee)
[![Buy Me a Coffee](https://img.shields.io/badge/Support-Buy%20Me%20a%20Coffee-ff7a18?style=for-the-badge&logo=paypal&logoColor=white)](https://paypal.me/RainerTok)

> **Community Hub, Downloads, BMW NBT Manager (Android APK) & Live Gallery:** **[https://nbt.metsavend.ee](https://nbt.metsavend.ee)**
> All software is 100% free & open-source (fork of [valinet/nbt-aacp](https://github.com/valinet/nbt-aacp)).

[![Latest release](https://img.shields.io/github/v/release/Metsavend/nbt-aacp?label=fork%20release)](https://github.com/Metsavend/nbt-aacp/releases/latest)
[![Upstream release](https://img.shields.io/github/v/release/valinet/nbt-aacp?label=upstream)](https://github.com/valinet/nbt-aacp/releases/latest)
[![License](https://img.shields.io/badge/license-PolyForm%20Noncommercial%20%2B%20GPL--3.0-blue)](#credits-and-license)

CarPlay and Android Auto on the original BMW NBT, iDrive 4 (F-series, 2013–2016). Plug the phone into the car's USB port and it
shows up on the iDrive screen, with sound through the car's speakers and the iDrive controller to drive it. Wireless
works too, with a small adapter or bridge board.

<img src="docs/images/carplay-on-nbt.jpg" width="700" alt="CarPlay on the BMW NBT screen">

### 5-Style 3D Windscreen HUD & 6WB/6WA Cluster (Live Switchable)

<img src="docs/images/hud-6wb-5styles.jpg" width="900" alt="Real BMW 6WB Cluster & Colour HUD Firmware — Classic BMW, Modern 3D, Street 3D, Sport Hollow, Minimal Bold">

*Real BMW 6WB cluster & colour HUD firmware running all 5 navigation styles live (with rounded BMW/DIN speed & camera badges).*

<img src="docs/images/hud-3d-styles.gif" width="700" alt="Animated 5-Style 3D Windscreen HUD — Classic BMW, Modern 3D, Street 3D, Sport Hollow, Minimal Bold">

*Animated preview rendered from `hud_modern_3d.hpp`.*

[![Install](https://img.shields.io/badge/Install-2ea44f?style=for-the-badge&logo=githubactions&logoColor=white)](#install)
[![Usage](https://img.shields.io/badge/Usage-0969da?style=for-the-badge&logo=readme&logoColor=white)](#usage)
[![Compatibility](https://img.shields.io/badge/Compatibility-0969da?style=for-the-badge&logo=bmw&logoColor=white)](#compatibility)
[![Troubleshooting](https://img.shields.io/badge/Troubleshooting-bf8700?style=for-the-badge&logo=stackoverflow&logoColor=white)](#troubleshooting)
[![Report a problem](https://img.shields.io/badge/Report%20a%20problem-cf222e?style=for-the-badge&logo=github&logoColor=white)](../../discussions/new?category=bug-reports)

A fork of [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto).

## Enabling Your Phone (Wired & Wireless)

> **Important:** After installing or updating, open CarPlay/AA (hold **BACK**), press **OPTION → Settings → Connections**, and **tick your phone's name** under **Wired (uses USB)** and/or **Wireless (uses Bluetooth and Wi-Fi)** — wireless CarPlay & Android Auto will not auto-connect until your phone is ticked in this list! (For Wireless, pair your phone with BMW Bluetooth first; no `BTAS_IAP` coding is needed.)

<img src="docs/images/connections-setup.jpg" width="700" alt="How to enable CarPlay and Android Auto per phone in iDrive Settings > Connections">

## Features

| | |
|---|---|
| **Phones** | Any Android phone (Android Auto) and any iPhone (CarPlay) |
| **Picture** | Full screen, up to 60 fps |
| **iDrive controller** | Controls the phone. Hold <kbd>BACK</kbd> to switch to it, <kbd>MENU</kbd> to go back to iDrive |
| **Steering wheel** | Skip and pause tracks |
| **Instrument cluster** | Turn arrows and the distance from the phone's navigation, in the 6WB and the 6WA cluster; in the head-up display on some cars ([docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md)) |
| **Voice assistant** | Hold the voice button for Siri or Google Assistant |
| **Sound** | Music and navigation through the car's speakers. CarPlay music reaches the amplifier unchanged (44.1 kHz, bit for bit at 0 dB gain); everything else goes through a high-quality resampler |
| **Calls** | A call pauses the music and resumes it afterwards |
| **Night mode** | Dark maps with the headlights on |
| **Parking sensors** | Steps aside for the parking view and comes back after |
| **Reconnecting** | Comes back by itself after unplugging the phone or restarting the car |
| **Wireless** | CarPlay and Android Auto without a cable, with a USB Wi-Fi stick (TP-Link Archer T3U, T3U Nano, T2U Nano or Mercusys MA30N) or the head unit's own Wi-Fi: [what to buy and how to set it up](docs/WIRELESS.md) |

## Compatibility

What owners reported, as of 2026-12-12. Add yours in [Compatibility Reports](../../discussions/new?category=compatibility-reports).

✅ Works · 🟡 Mixed: some owners couldn't connect, or it connected only once · ❌ Does not connect · – no reports

### By NBT software version

| NBT version | Cars | CarPlay | Android Auto | Last confirmed on | People | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| NBT\_L15184A | F10, F20, F30, F31, F36 | ✅ Works | ✅ Works | valinet 2026.12.09.17 | <details><summary>8</summary>✅ davkav · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/131">JayJay #131</a> (2026-12-11)<br>✅ lxfhfut · <a href="https://github.com/valinet/nbt-aacp/discussions/15">valinet discussion #15</a> (2026-12-11)<br>✅ nusuntcatalin · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/21">JayJay #21</a> (2026-11-26)<br>✅ wesknapp · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/91">JayJay #91</a> (2026-12-06)<br>✅ wj7106 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/63#issuecomment-7438294403">JayJay #63</a> (2026-12-05)<br>❌ lastcodeb · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/75">JayJay #75</a> (2026-12-03)<br>▫️ shenwrt · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/37#issuecomment-7259160572">JayJay #37</a> (2026-11-29)<br>▫️ tamasgara04 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/118">JayJay #118</a> (2026-12-10)</details> | One F20 116i could not finish CarPlay pairing. Australian units: picture only in Park. |
| NBT\_G14024I | F10, F32, F35 | ✅ Works | – | valinet, Dec 10 | <details><summary>3</summary>✅ bartekbilin · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/104#issuecomment-7583152242">JayJay #104</a> (2026-12-10)<br>✅ clausssik · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/111">JayJay #111</a> (2026-12-09)<br>✅ xchf6666-hub · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/56">JayJay #56</a> (2026-11-30)</details> | 6WA cluster: guidance from Apple Maps only. |
| NBT\_O16255A | F10, F11 | ✅ Works | ✅ Works | valinet 2026.12.11.24 | <details><summary>2</summary>✅ deimantasc2004 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/58">JayJay #58</a> (2026-11-30)<br>✅ voozie-f · <a href="https://github.com/valinet/nbt-aacp/discussions/31">valinet discussion #31</a> (2026-12-11)</details> |  |
| NBT\_K15072A | F10, F11 | ✅ Works | ✅ Works | valinet 2026.12.11.24 | <details><summary>2</summary>✅ kjauno · <a href="https://github.com/valinet/nbt-aacp/discussions/28">valinet discussion #28</a> (2026-12-11)<br>✅ papwel · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/105#issuecomment-7633536826">JayJay #105</a> (2026-12-11)</details> | No HUD directions. Wireless CarPlay dongles do not work. |
| NBT\_N16094A | F11 | ✅ Works | – | valinet 2026.12.04.13 | <details><summary>1</summary>✅ Kammelleon · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/89">JayJay #89</a> (2026-12-06)</details> |  |
| NBT\_I14472A | F32 | ✅ Works | – | JayJay 2026.12.08 | <details><summary>1</summary>✅ ranmal07 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/99">JayJay #99</a> (2026-12-08)</details> |  |
| NBT\_L14472A | F30 | ✅ Works | – | JayJay, Nov 28 | <details><summary>1</summary>✅ Qnos299 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/34">JayJay #34</a> (2026-11-28)</details> |  |
| NBT\_M15392A | F15 | ✅ Works | – | JayJay, Nov 28 | <details><summary>1</summary>✅ XXXXXXXXXXXXDEADXXXXXXXXX · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/35#issuecomment-7240319408">JayJay #35</a> (2026-11-28)</details> |  |
| NBT\_L14275A | F15 | ✅ Works | – | JayJay, Dec 11 | <details><summary>1</summary>✅ CichyBobo · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/140">JayJay #140</a> (2026-12-11)</details> | Unconfirmed: one short mention. |
| NBT\_M16044A | F15 | 🟡 Mixed | – | JayJay 2026.12.08 | <details><summary>1</summary>✅ mohb12 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/112">JayJay #112</a> (2026-12-09)</details> | Connected once, then never again. |
| NBT\_L15325B | F10 | ❌ Does not connect | – | – | <details><summary>1</summary>❌ sskamboj · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/86">JayJay #86</a> (2026-12-05)</details> | Three cables tried. |
| NBT\_D12505I | retrofit | – | – | – | <details><summary>1</summary>▫️ tsgeorge2011-cpu · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/37#issuecomment-7240854110">JayJay #37</a> (2026-11-28)</details> | Menu shows; projection did not start, phone not named. |
| NBT\_I14375A | F80 | – | – | – | 1 | Not installed yet. |

<details>
<summary><b>By car</b></summary>

| Car | Models | NBT versions | CarPlay | Android Auto | Last confirmed on | People | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- |
| F10 | 528i, 535d, 535i (2012–2016) | G14024I, K15072A, L15184A, L15325B, O16255A | 🟡 Mixed | ✅ Works | valinet 2026.12.11.24 | <details><summary>20</summary>✅ Angel-305 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/92">JayJay #92</a> (2026-12-07)<br>✅ bartekbilin · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/104#issuecomment-7583152242">JayJay #104</a> (2026-12-10)<br>✅ DogHop · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/31#issuecomment-7470658187">JayJay #31</a> (2026-12-07)<br>✅ giginson · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/10#issuecomment-7192890159">JayJay #10</a> (2026-11-26)<br>✅ jamillehussain · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/103">JayJay #103</a> (2026-12-08)<br>✅ nusuntcatalin · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/21">JayJay #21</a> (2026-11-26)<br>✅ papwel · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/105#issuecomment-7633536826">JayJay #105</a> (2026-12-11)<br>✅ Savchhhukkk · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/87">JayJay #87</a> (2026-12-05)<br>✅ sskamboj · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/87#issuecomment-7471900370">JayJay #87</a> (2026-12-07)<br>✅ tsgeorge2011-cpu · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/86#issuecomment-7434487953">JayJay #86</a> (2026-12-05)<br>✅ voozie-f · <a href="https://github.com/valinet/nbt-aacp/discussions/31">valinet discussion #31</a> (2026-12-11)<br>✅ yuldoshevislom1 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/93">JayJay #93</a> (2026-12-07)<br>▫️ AutoElectronic26 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/81#issuecomment-7448503730">JayJay #81</a> (2026-12-06)<br>▫️ brrynyukk · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/86#issuecomment-7533459423">JayJay #86</a> (2026-12-08)<br>▫️ cotovicivlad · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/132">JayJay #132</a> (2026-12-11)<br>▫️ erikprunaru2019-byte · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7305865951">JayJay #42</a> (2026-12-01)<br>▫️ istcmps-sudo · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/130#issuecomment-7589606343">JayJay #130</a> (2026-12-10)<br>▫️ kebabas1600 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/51">JayJay #51</a> (2026-11-30)<br>▫️ ketar3323 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/67#issuecomment-7443668421">JayJay #67</a> (2026-12-05)<br>▫️ qazz896799-stack · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/11">JayJay #11</a> (2026-11-25)</details> | 2 owners could not connect CarPlay (early JayJay build; NBT\_L15325B). |
| F15 | X5 (2014–2017) | L14275A, M15392A, M16044A | 🟡 Mixed | ✅ Works | JayJay 2026.12.08 | <details><summary>13</summary>✅ adamh-123 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/95">JayJay #95</a> (2026-12-08)<br>✅ CichyBobo · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/140">JayJay #140</a> (2026-12-11)<br>✅ mohb12 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/112">JayJay #112</a> (2026-12-09)<br>✅ OrpheeGT · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/8">JayJay #8</a> (2026-11-24)<br>✅ Tmasianas · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/69">JayJay #69</a> (2026-12-01)<br>✅ XXXXXXXXXXXXDEADXXXXXXXXX · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/35#issuecomment-7240319408">JayJay #35</a> (2026-11-28)<br>▫️ chiptuningpeja-commits · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/45">JayJay #45</a> (2026-11-29)<br>▫️ cotovicivlad · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/132">JayJay #132</a> (2026-12-11)<br>▫️ istcmps-sudo · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/130#issuecomment-7589606343">JayJay #130</a> (2026-12-10)<br>▫️ jacksonattwood · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/95#issuecomment-7582248925">JayJay #95</a> (2026-12-10)<br>▫️ lxwbmw · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/24">JayJay #24</a> (2026-11-27)<br>▫️ mmuratyavuz · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/30">JayJay #30</a> (2026-11-27)<br>▫️ TheTimkol · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/142">JayJay #142</a> (2026-12-11)</details> | One CarPlay connected once, then never again. Australian units: picture only in Park. |
| F30 | 320d, 320i, 325d (2013–2016) | L14472A, L15184A | ✅ Works | 🟡 Mixed | valinet 2026.12.09.17 | <details><summary>10</summary>✅ BMWF30CXX · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/14#issuecomment-7227314085">JayJay #14</a> (2026-11-27)<br>✅ dangamd · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/108#issuecomment-7564307877">JayJay #108</a> (2026-12-09)<br>✅ Nunovaz9117 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/113">JayJay #113</a> (2026-12-09)<br>✅ Qnos299 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/34">JayJay #34</a> (2026-11-28)<br>✅ Snaggly · <a href="https://github.com/valinet/nbt-aacp/discussions/14">valinet discussion #14</a> (2026-12-10)<br>▫️ bartek-lab · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/135">JayJay #135</a> (2026-12-11)<br>▫️ panovdmitry · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/32">JayJay #32</a> (2026-11-27)<br>▫️ skaudziusandrius-ops · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/36">JayJay #36</a> (2026-11-28)<br>▫️ tamasgara04 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/118">JayJay #118</a> (2026-12-10)<br>▫️ tsgeorge2011-cpu · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/32#issuecomment-7240642349">JayJay #32</a> (2026-11-28)</details> | Android Auto: one Communication Error 22 on JayJay 2026.11.24.2. |
| F11 | 530d, 535i (2012–2015) | K15072A, N16094A, O16255A | ✅ Works | ✅ Works | valinet 2026.12.11.24 | <details><summary>9</summary>✅ deimantasc2004 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/58">JayJay #58</a> (2026-11-30)<br>✅ hahmed155 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/42">JayJay #42</a> (2026-11-29)<br>✅ K2xan · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/129">JayJay #129</a> (2026-12-10)<br>✅ Kammelleon · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/89">JayJay #89</a> (2026-12-06)<br>✅ kjauno · <a href="https://github.com/valinet/nbt-aacp/discussions/28">valinet discussion #28</a> (2026-12-11)<br>✅ Metsavend · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/133">JayJay #133</a> (2026-12-11)<br>✅ superfun2k26 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/3#issuecomment-6874007607">JayJay #3</a> (2026-11-14)<br>▫️ Ku3aszek · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/83">JayJay #83</a> (2026-12-04)<br>▫️ vldbg · <a href="https://github.com/valinet/nbt-aacp/discussions/30">valinet discussion #30</a> (2026-12-11)</details> | No HUD directions. |
| F20 | 116i, 125i, M135i (2013–2015) | L15184A | 🟡 Mixed | ✅ Works | JayJay 2026.12.08 | <details><summary>5</summary>✅ JVGomesBR · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/72">JayJay #72</a> (2026-12-03)<br>✅ lapactm · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/116">JayJay #116</a> (2026-12-09)<br>✅ wesknapp · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/91">JayJay #91</a> (2026-12-06)<br>❌ lastcodeb · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/75">JayJay #75</a> (2026-12-03)<br>▫️ dennisfazio02-ita · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/107">JayJay #107</a> (2026-12-08)</details> | One 116i could not finish CarPlay pairing. |
| F31 | 320d (2012–2014) | L15184A | ✅ Works | ✅ Works | valinet 2026.12.09.17 | <details><summary>5</summary>✅ 29rsvkxvtr-eng · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/134">JayJay #134</a> (2026-12-11)<br>✅ aurimelisltu · <a href="https://github.com/valinet/nbt-aacp/discussions/16">valinet discussion #16</a> (2026-12-11)<br>✅ davkav · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/131">JayJay #131</a> (2026-12-11)<br>✅ radoslaw-gasior1 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/41">JayJay #41</a> (2026-11-28)<br>✅ Tdtype · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/67">JayJay #67</a> (2026-12-01)</details> |  |
| F16 | X6 | – | ✅ Works | – | JayJay 2026.11.26 | <details><summary>2</summary>✅ tsgeorge2011-cpu · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/74#issuecomment-7385981748">JayJay #74</a> (2026-12-03)<br>▫️ ozi-e · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/23#issuecomment-7215562513">JayJay #23</a> (2026-11-27)</details> |  |
| F18 | 535Li (2013, 2016) | – | ✅ Works | – | JayJay 2026.12.08 | <details><summary>2</summary>✅ mjd7tgb7bd-lgtm · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7616968694">JayJay #42</a> (2026-12-11)<br>▫️ hgu97355-commits · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/30#issuecomment-7328971687">JayJay #30</a> (2026-12-01)</details> |  |
| F32 | 430d (2014–2015) | G14024I, I14472A | ✅ Works | – | JayJay 2026.12.08 | <details><summary>2</summary>✅ clausssik · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/111">JayJay #111</a> (2026-12-09)<br>✅ ranmal07 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/99">JayJay #99</a> (2026-12-08)</details> |  |
| F35 | 328Li (2012–2014) | G14024I | ✅ Works | – | JayJay 2026.11.27 | <details><summary>2</summary>✅ CometDream0612 · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/43">JayJay #43</a> (2026-11-29)<br>✅ xchf6666-hub · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/56">JayJay #56</a> (2026-11-30)</details> |  |
| F36 | 428i (2014) | L15184A | ✅ Works | – | valinet 2026.12.09.17 | <details><summary>2</summary>✅ kakarotblue · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7312663661">JayJay #42</a> (2026-12-01)<br>✅ lxfhfut · <a href="https://github.com/valinet/nbt-aacp/discussions/15">valinet discussion #15</a> (2026-12-11)</details> | Australian unit: picture only in Park. |
| F02 | 730Li (2014) | – | ✅ Works | – | valinet 2026.12.04.13 | <details><summary>1</summary>✅ sssssgwc-code · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/73#issuecomment-7458815652">JayJay #73</a> (2026-12-06)</details> | Rear-seat entertainment: no media sound. |
| F34 | 2014 | – | – | ✅ Works | valinet 2026.12.09.17 | <details><summary>1</summary>✅ nickgzz · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/51#issuecomment-7598004769">JayJay #51</a> (2026-12-10)</details> | Android Auto crashes when the rear camera engages. |
| F80 | M3 (2015) | – | ✅ Works | ✅ Works | JayJay 2026.11.28 | <details><summary>1</summary>✅ gotalittlesoul · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/97">JayJay #97</a> (2026-12-08)</details> |  |
| F85 | X5 M (2016) | – | – | – | – | <details><summary>1</summary>▫️ ilhamaz · <a href="https://github.com/JayJay3071/nbt-android-auto/issues/41#issuecomment-7288357725">JayJay #41</a> (2026-11-30)</details> | Only a report about sound with the hardware decoder. |

</details>

## Install

> [!CAUTION]
> Only for the original NBT (iDrive 4). **Not** for CIC (iDrive 3), NBT Evo (iDrive 5 and 6), EntryNav or later
> iDrive generations.
>
> **Check which unit you have:** <kbd>MENU</kbd> → Navigation → press <kbd>OPTION</kbd> → scroll to the bottom → **Navigation system
> version**. The map name has to contain **NEXT**, for example `Road Map EUROPE EAST NEXT 2025` (region and year don't
> matter). In coding tools the unit should show up as **HU_NBT**.

> [!WARNING]
> Experimental software that modifies the vehicle's head unit. Installation or use may cause an inoperable head unit,
> unexpected restarts, or loss of other functionality. Read the [disclaimer](#disclaimer-and-limitation-of-liability)
> and the [known limitations](#known-limitations) before proceeding.

### Option A — USB Stick Install (No ENET cable, No SSH, No coding needed ✅)

Verified live on real BMW NBT head units — you only need a **FAT32 (MBR) USB stick**:

1. Download **`NBT-AndroidAuto-Installer-*.exe`** from [Releases](../../releases) and run it on Windows.
2. Switch **Method** to **`USB stick`**, select your USB drive (e.g. `D:\`), tick:
   - **`Format the drive as FAT32 first`** *(works up to 2 TB on Windows 11 24H2+; note: the USB stick must use an **MBR** partition table, not GPT)*.
   - **`Install with SRM (without REMOTE_HMI coding)`** if your car does **not** have `REMOTE_HMI` / `TERMINAL_UI` coded.
3. Click **`Write USB update`** — this writes and verifies **`UPD12345.BIN`** on the USB stick.
4. In the car (**engine OFF, ignition ON, gear in P**, unplug other USB devices): plug the USB stick into the **armrest USB port**, wait ~15 seconds, and open **Settings → Software update → Update software → USB**.
   - **Normal BMW messages to expect:** BMW's SWIP extractor unpacks our files in the background and then iDrive will typically display **`"Operation currently not available. Please try again later."`** (or *"Update incompatible"*). **This is completely normal** because `UPD12345.BIN` is not a BMW firmware update.
5. **Unplug the USB stick** and **reboot iDrive** (hold the radio volume/power knob for ~25–30 seconds until the screen goes black and the BMW logo reappears).
6. When iDrive boots up, a red stability check banner appears at the bottom: **`Checking new version for stability (2:00)...`** — **do not lock the car or turn off ignition** until the 2-minute countdown finishes!
7. Once complete, hold <kbd>BACK</kbd> for 2 seconds to open CarPlay / Android Auto, then enable your phone under **OPTION → Settings → Connections** (and optionally enable **Web UI** / **SSH on port 8000** under **Developer Options** for future phone/Wi-Fi updates).

---

### Option B — Laptop-Free Android Phone Install (USB-C ENET + BMW NBT Manager v1.6.5+ ✅)

No Windows/Mac laptop needed! Verified on real BMW F-Series `HU_NBT` — using **[BMW NBT Manager v1.6.5+ (Android APK)](https://nbt.metsavend.ee/#store)**, an **OBD-II ENET cable**, and a standard **USB-C to RJ45 Ethernet adapter** (or Wi-Fi ENET adapter), you can unlock SSH and run the complete first-time installation straight from your Android phone:

<a href="https://nbt.metsavend.ee/guides.html#install">
  <img src="docs/images/enet-phone-install.gif" width="820" alt="BMW NBT Manager v1.6.5 Laptop-Free USB-C ENET SSH Unlock and First-Time Install Walkthrough">
</a>

> 🎬 **Full 720p HD Video Guides:** [**Watch in English (MP4)**](https://nbt.metsavend.ee/img/enet-phone-install-en.mp4) · [**Vaata eesti keeles (MP4)**](https://nbt.metsavend.ee/img/enet-phone-install-et.mp4) · [**Full Interactive Guide on nbt.metsavend.ee**](https://nbt.metsavend.ee/guides.html#install)

<img src="docs/images/enet-phone-install-6steps.jpg" width="900" alt="6-Step Visual Guide: Laptop-Free First-Time Install from Android Phone via USB-C ENET">

1. **Tap 1st — `Settings → 1. Download OTA`:**
   Install and open **[BMW NBT Manager (`v1.6.5+`)](https://nbt.metsavend.ee/#store)** on your Android phone, tap the **Settings** tab, scroll down to **HU_NBT SSH Unlock**, and tap **`1. Download OTA`**. The app downloads and SHA-256 verifies the latest release offline on your phone over 4G/5G or Wi-Fi *(thanks to Dual-Network routing, this even works while the car cable is already plugged in!)*.
2. **Tap 2nd — Plug USB-C ENET & tap `Check HU_NBT`:**
   Turn your BMW **ignition ON** (engine OFF) and plug the **OBD ENET cable + USB-C Ethernet adapter** into your phone. Wait until the top status card turns green (`CAR: OBD ENET CONNECTED`), then tap **`Check HU_NBT`** — this verifies original `BTLD_00001275`, detects ZGW/HU IP and SSH state, and unlocks the safety-gated action buttons.
3. **Tap 3rd (only if SSH is closed) — `Unlock SSH`:**
   If `Check HU_NBT` reports `SSH: CLOSED`, tap the green **`Unlock SSH`** button once — it unlocks standard QNX SSH (port `22`) directly over ENET with **no password needed**. *(If it already shows `SSH: OPEN`, skip straight to Step 4!)*
4. **Tap 4th — `2. First-Time Install (SSH)`:**
   Tap the blue **`2. First-Time Install (SSH)`** button, confirm SSH port (`22`, or `31` for HUTool), enter the NBT `root` password (remembered automatically for next time), and tap **Start SSH Install**.
5. **Wait for `100% — Completed!`:**
   All **46 files** are uploaded over SSH and verified byte-for-byte on QNX (`33% → 90% Swapping iDrive plugin loader → 100%`), after which `HU_NBT` reboots automatically.
6. **Wait 2 Minutes on BMW iDrive:**
   After reboot, BMW iDrive displays **`Checking new version for stability (1:46)...`**. **Keep ignition ON for 2 full minutes** — do not lock the car or reboot manually until the countdown finishes. Hold iDrive <kbd>BACK</kbd> to launch Wireless CarPlay, Android Auto & 3D HUD!

<details>
<summary><b>🇪🇪 Eesti keeles — Arvutivaba esmane SSH avamine ja paigaldus otse Androidi telefonist (USB-C ENET)</b></summary>

<br>

Sülearvutit pole enam autosse vaja! **[BMW NBT Manager v1.6.5+ Android äpi](https://nbt.metsavend.ee/#store)**, **OBD-II ENET kaabli** ja tavalise **USB-C → RJ45 võrguadapteriga** saad SSH lukust lahti teha ja kogu CarPlay / Android Auto / 3D HUD tarkvara paigaldada otse telefonist ([**Vaata eestikeelset HD videot**](https://nbt.metsavend.ee/img/enet-phone-install-et.mp4)):

1. **1. vajutus — `Settings → 1. Download OTA`:** Ava **BMW NBT Manager**, vali paremalt vahekaart **Settings**, keri kaardini **HU_NBT SSH Unlock** ja vajuta esimesena **`1. Download OTA`**. Äpp laeb uusima paketi telefoni ja kontrollib SHA-256 räsi üle 4G/5G või Wi-Fi (töötab samal ajal ka siis, kui auto kaabel on juba telefonis!).
2. **2. vajutus — Ühenda USB-C ENET kaabel ja vajuta `Check HU_NBT`:** Pane auto **süüde sisse** (mootor seisab) ning ühenda OBD ENET kaabel läbi USB-C adapteri telefoni. Oota kuni ülemine riba läheb roheliseks (`CAR: OBD ENET CONNECTED`) ja vajuta **`Check HU_NBT`** — äpp kontrollib `BTLD_00001275` alglaadurit, leiab IP ja SSH oleku ning teeb alumised nupud lukust lahti.
3. **3. vajutus (ainult siis, kui SSH on suletud) — `Unlock SSH`:** Kui kontroll näitas `SSH: CLOSED`, vajuta ühe korra rohelist nuppu **`Unlock SSH`** — see avab raadio SSH pordi (`22`) otse üle kaabli (**ühtegi parooli pole avamiseks vaja**). *(Kui üleval näitab juba `SSH: OPEN`, jäta see samm vahele ja liigu kohe 4. sammu juurde!)*
4. **4. vajutus — `2. First-Time Install (SSH)`:** Vajuta sinist nuppu **`2. First-Time Install (SSH)`**, kinnita SSH port (`22`, või `31` HUTool korral), sisesta NBT `root` parool (äpp jätab parooli automaatselt meelde) ja vajuta **Start SSH Install**.
5. **Oota kuni ilmub `100% — Completed!`:** Kõik **46 faili** laetakse üle SSH raadiosse ja kontrollitakse bait-baidilt üle (`33% → 90% Swapping iDrive plugin loader → 100%`), misjärel teeb `HU_NBT` automaatselt restardi.
6. **Oota BMW iDrive ekraanil 2 minutit:** Pärast taaskäivitust kuvab iDrive teate **`Checking new version for stability (1:46)...`**. **Hoia süüde sees 2 minutit** — ära lukusta autot ega tee käsitsi restarti enne loenduri lõppu. Seejärel hoia iDrive <kbd>BACK</kbd> nuppu all ja CarPlay, Android Auto ning 3D HUD ongi valmis!

</details>

---

### Option C — Classic Laptop ENET / SSH Install

#### Requirements (before you start)

- [ ] **BMW with the original NBT**: a map name with **NEXT** and **HU_NBT** in coding tools (see the caution box above). CIC,
  NBT Evo and EntryNav are not supported.
- [ ] **REMOTE_HMI turned on in the HU_NBT coding** *(or tick **Install with SRM** in the installer — no coding needed)*.
  The CarPlay / Android Auto page runs inside iDrive's remote HMI. `REMOTE_HMI` alone has been confirmed to work on
  real cars even when `TERMINAL_UI` is not active (and without `6NR`), though some units may also need `TERMINAL_UI`
  enabled. You can code them with E-Sys or BimmerCode if not using SRM.
- [ ] **A Windows laptop.** Other systems can use the Python version of the installer.
- [ ] **An ENET cable** from the laptop to the OBD port, with the ignition on.
  - The NBT is normally at `169.254.199.99`.
  - Sometimes it isn't there, for example after the head unit restarted and the gateway didn't answer. In that case
    the NBT picks another `169.254.x.x` address for itself.
  - SSH normally answers on port `22`. If you unlocked it with a USB file made by HU Tool, it's on port `31`
    instead: enter `31` in the installer's **Port** field.
- [ ] **SSH root access to the NBT.** The stock unit doesn't allow it, so you need to unlock it once, for example with
  FeatureInstaller and a feature code (FC), or through the debug serial port
  ([docs/SSH-ACCESS-SERIAL.md](docs/SSH-ACCESS-SERIAL.md)).
- [ ] **A good quality USB cable that carries data**, plugged into the NBT's own USB port.
- [ ] **For wireless (optional):** a USB Wi-Fi stick, one of exactly these: TP-Link Archer T3U, Archer T3U Nano, Archer T2U
  Nano or Mercusys MA30N. Others aren't recognised. A car with a Wi-Fi antenna can do without one. The guide:
  [docs/WIRELESS.md](docs/WIRELESS.md).

### Steps

1. **Download the installer** from [Releases](../../releases): the `.exe` on Windows, the `-python.zip` anywhere
   else ([how to run it](installer/README.md#without-the-app-windows-macos-linux)).
2. **Connect the laptop** with the ENET cable and turn the ignition on.
   - Make sure the car's battery is well charged first; if it's low, don't start. The install usually takes a few
     minutes. A battery charger or power supply isn't required, but use one if you have it.
3. **Run the installer** and fill in the window:
   - **NBT IP address**: `169.254.199.99` is already there. Change it only if your NBT answers at another address.
   - **Port**: `22`, or `31` if you unlocked SSH with HU Tool.
   - **User**: `root`. Leave it.
   - **Password**: the NBT's root password.
   - **Slot**: leave it on *the one not running (default)*.
4. **Click Install / Update** and wait. Every file shows up as `write` (copied) or `same` (already there). It's done
   when the last line says **Done. Now restart iDrive …**
   - If it stops with an error while copying (`Read-back mismatch`, `Command failed`, `Timeout`), click
     **Install / Update** again. It carries on where it stopped.
   - Any other error: see [Installer messages](#installer-messages).
5. **Restart the head unit** with **Reboot head unit** in the installer. Holding the power button for 30–60 seconds
   also works, but not on every unit.
   - On the first start a new version checks itself for **2 minutes**. It's a safety net: a version that crashes is
     not started again, so your unit can't get stuck in a boot loop. A red box at the bottom of the screen counts
     down. Don't turn off the ignition, lock the car or reboot until it turns green. If the check is cut short, that
     version won't be started again until you install it once more.
6. **Plug in your phone and tick it once.** Hold <kbd>BACK</kbd> to open the CarPlay / Android Auto screen, press
   <kbd>OPTION</kbd>, then **Settings** > **Connections** > **Wired (uses USB)**, and tick your phone in the list. Without
   the tick the phone stays with iDrive, as before. For wireless tick it under **Wireless** instead
   ([docs/WIRELESS.md](docs/WIRELESS.md)).
7. **Wait.** The screen shows on two lines what it's doing, for example *waiting for the iPhone on USB* or *Tap Trust on
   the iPhone*. It's done when the phone's screen shows up.
   - The **first** connection can take up to **3 minutes**: the NBT makes its security keys once, and an iPhone asks
     whether to **Trust** the car (tap Trust and enter your code). After that it usually connects in 10–30 seconds.
   - Keep the phone unlocked, and don't unplug or replug the cable while it's connecting, or it has to start over.
   - How to open it later and get around: [Usage](#usage).

**Updating:** run the new release's installer the same way. Your settings stay. Coming from 2026.12.14.48 or older, tick
your phone once (step 6).

**Removing:** click **Uninstall**, then restart the head unit.

## Usage

Open it from <kbd>MENU</kbd> → **Multimedia** → **CarPlay / Android Auto** (it takes the place of BMW's Online
Entertainment row), or just hold <kbd>BACK</kbd> on any iDrive screen.

| Button | On an iDrive screen | While CarPlay / Android Auto is open |
|---|---|---|
| <kbd>BACK</kbd>, hold | Opens CarPlay / Android Auto | Goes back to the iDrive screen you came from |
| <kbd>BACK</kbd>, short press | Back, as usual | Back inside the phone, like the phone's own back button |
| <kbd>MENU</kbd> | iDrive's main menu, as usual | Goes to iDrive's main menu. The phone keeps running |
| <kbd>MEDIA</kbd>, <kbd>COM</kbd>, <kbd>NAV</kbd> | As usual | Go to that iDrive screen. The phone keeps running |
| <kbd>OPTION</kbd> | As usual | Opens the option panel with **Settings** |
| Controller: turn, tilt, push | As usual | Moves around the phone's screen |

It also opens by itself the first time a phone connects after the car starts. Without a phone plugged in, holding
<kbd>BACK</kbd> shows the connection status.

### Settings

How to get there:

1. Open the CarPlay / Android Auto screen: hold <kbd>BACK</kbd>, or go to <kbd>MENU</kbd> → **Multimedia** →
   **CarPlay / Android Auto**.
2. While it's on screen, press <kbd>OPTION</kbd>.
3. Choose **Settings**.

The menu has one page per topic. Options marked **\*** only take effect after the NBT reboots (**System** > **Reboot**).

**Connections**: which phones are used. A phone connects only once it's ticked here.

| Option | What it does | Default |
|---|---|---|
| Wired (uses USB) | The phones that were plugged in, a tick for each one to use. **Limit supplied power for connected device**: tick it when the iPhone keeps dropping CarPlay right after connecting, as on some cars it leaves USB the moment it is offered 1000 mA; it then charges more slowly. **Manage USB devices** forgets phones. | |
| Wireless (uses Bluetooth and Wi-Fi) | The phones paired with the car, a tick for each one to use without a cable ([docs/WIRELESS.md](docs/WIRELESS.md)). **Manage Bluetooth devices** opens iDrive's own page. | |
| Bring session to front | When CarPlay / Android Auto opens by itself: Never, Only at startup (the first phone after the car starts) or Always. | Only at startup |
| Keep phone connected \* | Automatic: CarPlay calls go through CarPlay, without the car's Bluetooth. Always: calls go over Bluetooth as before. Android Auto always keeps Bluetooth. | Automatic |

<details>
<summary><b>Show all other options</b></summary>

**Display**

| Option | What it does | Default |
|---|---|---|
| Layout | Full screen, Split screen (a narrower picture that leaves room for iDrive's split screen) or MINI (leaves the round display's edges free). From the next connection. | Full screen |
| Driver side | Which side the CarPlay dock and the Android Auto bar sit on. Automatic follows the car. | Automatic |
| Suggested Appearance | Light or dark maps. Automatic follows the headlights. | Automatic |
| Overlay | A box with trip data, vehicle data or both over the picture; **Show overlay on the left side**; **Show frame rate**. | None |

**Sound**

| Option | What it does | Default |
|---|---|---|
| Listen to CarPlay / Android Auto | Switches the car's sound to the phone and starts playing. Greyed out without a phone. | – |
| Audio gain | Makes the phone's music and navigation louder or quieter than other sources, −24 to +24 dB. You hear it as you turn the controller. Calls aren't affected. | 0 dB |
| Show volume changes | How the volume shows on the picture when you change it: Regular (the car's own bar), Compact (a small bar at the top) or Disabled. | Regular |
| Playback method \* | Which of the car's sources plays the phone's sound: Automatic (F3, Online Entertainment) or Legacy (F6). Try Legacy only if CarPlay / Android Auto plays no music in your car (see [Troubleshooting](#troubleshooting)). | Automatic |
| Resume playback when session starts | When the phone connects, the car switches to its sound and starts playing. | On |
| Always resume playback when displaying the image | If the phone was playing when you went to iDrive, coming back switches the sound back to the phone and carries on. | On |
| Restore audio source when session ends | When the phone disconnects, the car goes back to the source you had before (radio, Bluetooth, …). | On |
| Mute audio when announcing navigation | Off: the music gets quieter during a navigation prompt. On: the music is muted. | Off |

**Interaction**

| Option | What it does | Default |
|---|---|---|
| Hold BACK button to open CarPlay / Android Auto | Holding <kbd>BACK</kbd> on any iDrive screen opens it. Off: <kbd>BACK</kbd> works only as in normal iDrive. | On |
| Hold steering wheel voice button for Siri / Gemini | Off: it stays BMW voice control. | On |
| Use controller touchpad in CarPlay / Android Auto | For a controller with a touch surface on top: swipe up or down to turn, left or right to tilt, double tap to push. | Off |
| Forward controller buttons when a session is running | <kbd>MEDIA</kbd>, <kbd>TEL</kbd>, <kbd>NAV</kbd> and a long press of the controller open the phone's music, phone, navigation app or home screen instead of iDrive's. <kbd>TEL</kbd> only when no phone is connected to iDrive over Bluetooth. | None |
| BMW app should | What the car icon in CarPlay / Android Auto does: Send BACK, Send MENU, Shortcut 8 or Do nothing. | Send BACK |

**Navigation**

| Option | What it does | Default |
|---|---|---|
| Show directions in cluster / HUD | Turn arrows, distance and street from the phone's navigation in the instrument cluster and the head-up display ([docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md)). | On |
| Show speed limit | Waze only: the speed limit sign on Waze's map next to the arrow, in the cluster and the head-up display, while the map is on screen. It's the map's limit, not the car's own sign. | Off |
| Mute audio when announcing navigation | The same option as in Sound. | Off |
| Offer CarPlay / Android Auto data from vehicle's GPS \* | The phone's maps take the car's position instead of the phone's GPS. CarPlay also gets the car's speed and, where the car gives wheel and yaw data, a position in tunnels ([details](docs/CARPLAY.md#the-cars-gps)). | Off |
| Dead reckoning | What was learned of your car's wheels and turns for tunnels, where there is no GPS. **Reset dead reckoning learning** starts again. Greyed out without the option above. | |

**System**

| Option | What it does | Default |
|---|---|---|
| Developer Options > Logging > Enable persistent logging \* | Keeps the logs after a restart, for bug reports (up to 20 MB). | Off |
| Developer Options > Enable web interface | iDrive in a laptop's browser over the ENET cable ([docs/REMOTE.md](docs/REMOTE.md)). | Off |
| Developer Options > Hide image | Hides the picture while everything else keeps running. | Off |
| Developer Options > Decode picture in software \* | Decodes the picture with the NBT's processor instead of its video chip. | Off |
| Developer Options > Limit display rate to 30 FPS \* | Asks the phone for 30 frames per second instead of up to 60. | Off |
| Developer Options > Android Auto DPI | Size of Android Auto's text and icons, 100 to 200. Changing it reconnects the phone. | 150 |
| Developer Options > Rounded corners in CarPlay | Rounded screen corners instead of square ones. | Off |
| Developer Options > Phone button shows Favourites first | The steering wheel's <kbd>PHONE</kbd> button shows the iPhone's favourites first in the instrument cluster. Greyed out with Keep phone connected: Always. | Off |
| Reset | Puts every option back to its default (asks first). Phones have to be ticked again. | |
| Reboot | Restarts the NBT (asks first). | |
| About | The version in each slot, and a button to reboot into the other one. | |

</details>

## Troubleshooting

**There's no CarPlay / Android Auto in Multimedia, and holding <kbd>BACK</kbd> does nothing.** CarPlay / Android Auto
isn't running at all. Check that:
- `REMOTE_HMI` is active in the HU_NBT coding (or reinstall with **SRM** ticked). `REMOTE_HMI` alone works on many
  units even without `TERMINAL_UI` or `6NR`, though some older units also needed `TERMINAL_UI` or `6NR` in the vehicle
  order.
- you restarted the head unit after installing.
- the 2-minute check after the first start wasn't cut short.

If none of that helps, or it stopped working after a crash or a coding change, run **Install / Update** again.

**CarPlay / Android Auto is in Multimedia, but holding <kbd>BACK</kbd> does nothing.** Check that **Hold BACK button to
open CarPlay / Android Auto** is ticked in [Settings](#settings) > Interaction.

**The phone is plugged in or paired, but nothing starts.** Tick it in [Settings](#settings) > Connections, under Wired or
Wireless. For wireless see [docs/WIRELESS.md](docs/WIRELESS.md#if-it-doesnt-connect).

**CarPlay keeps going connected / disconnected, or the Trust prompt disappears.** Most of the time it's the cable, a
dirty port on the phone or not enough power. Use a good data cable straight into the NBT's USB port, without adapters.

**No turn arrows in the instrument cluster.** With CarPlay, Apple Maps and Google Maps send them (both tried in a car);
Waze doesn't, so its turn card is read off a second screen the iPhone is given for it. What each cluster and head-up display shows: [docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md). On a 6WB the head-up display shows the same by itself. Check that Navigation > **Show directions in cluster / HUD** is
ticked. The plug-in asks the cluster at every start whether it's a 6WA or a 6WB; `/fs/ram3/nbt-cluster.log`
says what it found (`[cluster] detected …`). If that's wrong for your car, decide it yourself over SSH and restart the
head unit: `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster-6wa` (or `cluster-6wb`).

**6WA with a head-up display (test).** `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-6wa` and restart: the 6WA's arrow
is also drawn into the HUD, with the distance to the turn and the street next to it (those tried on an F10). Works on an F31 and an F10 ([discussion 38](../../discussions/38)): with iDrive's HUD navigation setting
on, the arrow is in the HUD; off, in the cluster. An F15's or F11's HUD takes the arrow from other buffers and shows
only every second one for now ([#10](../../pull/10) is being tested). A line like `0.63,60,51` in that file (scale, centre x, centre y)
moves and sizes it.

**6WA whose HUD shows the cluster's arrow too low (test).** On some 6WAs (an F34 of 2014, [discussion 69](../../discussions/69))
the HUD shows the cluster's own arrow. With iDrive's HUD navigation kept on, `echo 0.66,58,45 > /var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-6wa-05`
and a restart draw it at the HUD's size ([CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md)).

**6WA or its HUD shows nothing of ours, BMW's navigation off (test).** On an F34 ([discussion 69](../../discussions/69)) the
cluster opens its guidance area only when BMW's navigation says a route is active. `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/guidance-active`
makes the plug-in say so while it shows a route, and the opposite when it hides it ([CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md)).

**No music, but calls and navigation prompts work.** Some cars play nothing on the F3 source. Set **Audio source** to
**F6** in the advanced settings and restart the head unit. F6 is a workaround: the sound may not come back after the
parking display, and rear-seat entertainment does not get it. Seen so far on NBT\_B13322A; we are working on making F3
play there ([discussion #45](https://github.com/valinet/nbt-aacp/discussions/45)).

**CarPlay or Android Auto doesn't come back after reversing.** A known problem that's still being worked on. Hold <kbd>BACK</kbd>
to open it again.

### Installer messages

<details>
<summary><b>Show all messages</b></summary>

When the installer stops with a line starting with **Error:**, nothing breaks: the version you already had keeps
running and the half-copied one is never started. Fix what the table says and click **Install / Update** again.

| Message | What it means | What to do |
|---|---|---|
| `No connection to …` | The laptop can't reach the NBT at that address. | Check the ENET cable and that the ignition is on. If the address is right, try again: after a restart the NBT sometimes uses another `169.254.x.x` address for a while. |
| `Login failed` | The NBT answered but didn't accept the user or password. | Check the root password. If you never unlocked SSH on this unit, do that first (see [Requirements](#requirements-before-you-start)). |
| `This is not a QNX head unit` | Something answered at that address, but it isn't a head unit. | Check the IP address. |
| `Unsupported head unit: … not found` | It's a head unit, but parts of the original NBT software are missing. | This isn't an original NBT (for example an NBT Evo), so it can't be installed. |
| `The HMI data directory is read-only` | The folder the installer writes to can't be written right now. | Restart the head unit and try again. If it stays, send a bug report. |
| `warning DSI library` or `warning DisplayManager` | A part that the controller or the picture uses wasn't found. The install carries on. | Nothing yet. If the controller or the picture doesn't work afterwards, send a bug report. |
| `warning another Android Auto solution (NbtAad) is installed` | Another Android Auto add-on is already on the unit. | Don't use both at once. |
| `Payload missing` | The installer can't find its own files. | Unzip the whole download again. For the Python version, keep the `payload` folder next to the script. |
| `Payload damaged` | A file in the download doesn't match its checksum. | Download the installer again. |
| `The package is from before the slots` | An old package. | Download the current release. |
| `Read-back mismatch` | A copied file read back from the NBT doesn't match what was sent. | Click **Install / Update** again. It carries on where it stopped and skips the files that are already fine. |
| `Command failed` | A command on the NBT returned an error. | Click **Install / Update** again. |
| `Timeout` | A command on the NBT didn't finish within 2 minutes. | Click **Install / Update** again. |
| `Refused, nothing of it sent to the head unit` | The installer's own safety check stopped a command that would have touched something outside its two folders. Nothing was sent. | Send a bug report; trying again won't help. |
| `paramiko is missing` | Python version only: a library it needs isn't installed. | Run `pip3 install "paramiko>=3.4,<4"`. |
| `only offers ssh-rsa host keys` | Python version only: paramiko 4 can't talk to the NBT's older SSH keys. | Run `pip3 install "paramiko>=3.4,<4"`. |

If the same error keeps coming back, click **Save diagnostic logs** and attach the zip to a
[bug report](../../discussions/new?category=bug-reports).

</details>

## Known limitations

- Off-the-shelf wired-to-wireless CarPlay adapters do not work: they need a USB role switch the NBT cannot do. Use a USB
  Wi-Fi stick instead ([docs/WIRELESS.md](docs/WIRELESS.md)); only the four listed there are recognised.
- CarPlay calls go through the car's own call audio without Bluetooth by default, and the <kbd>PHONE</kbd> key shows the
  iPhone's recent calls in the instrument cluster ([docs/CARPLAY.md](docs/CARPLAY.md),
  [docs/CLUSTER-LISTS.md](docs/CLUSTER-LISTS.md)). If calls don't work for you, set Connections > **Keep phone
  connected** to Always to keep them on Bluetooth (after a reboot).

## Reporting problems

Click **Save diagnostic logs** in the installer and attach the zip to a
[bug report](../../discussions/new?category=bug-reports) in Discussions; the form asks for the car, the NBT version and
the phone. After the head unit restarted by itself, save them before you switch off: the zip then also has what the
head unit kept of the restart on its own storage (its watchdog's report, the graphics hang recorder's snapshots). How a release works on your car as a whole goes to
[Compatibility Reports](../../discussions/new?category=compatibility-reports).

## Documentation

**Using it**

| | |
|---|---|
| [docs/CARPLAY.md](docs/CARPLAY.md) | Wired CarPlay on the NBT: USB, the Apple chip, iAP2, AirPlay |
| [docs/WIRELESS.md](docs/WIRELESS.md) | **Wireless CarPlay and Android Auto: what to buy, setting it up, when it doesn't connect** |
| [docs/WIRELESS-BRIDGE.md](docs/WIRELESS-BRIDGE.md) | Wireless CarPlay through the Radxa ZERO 3W bridge board |
| [docs/WIRELESS-LOCAL-WIFI.md](docs/WIRELESS-LOCAL-WIFI.md) | How wireless works inside: the sticks' drivers, the own Wi-Fi module, Bluetooth, `wifi.conf` |
| [docs/WIRELESS-ANDROID-AUTO.md](docs/WIRELESS-ANDROID-AUTO.md) | How wireless Android Auto works inside |
| [docs/SSH-ACCESS-SERIAL.md](docs/SSH-ACCESS-SERIAL.md) | Unlocking SSH through the debug serial port |
| [docs/DECODER.md](docs/DECODER.md) | Picture, settings files, hardware decoding, trip computer box |
| [docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md) | Turn-by-turn in the instrument cluster and the head-up display: what each one shows, options |
| [docs/CLUSTER-LISTS.md](docs/CLUSTER-LISTS.md) | The instrument cluster's lists: calls, track, overlay menu |
| [docs/FORK-CHANGES.md](docs/FORK-CHANGES.md) | Controller, steering wheel, audio sources, microphone, iDrive page |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each release |

**Working on it**

| | |
|---|---|
| [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) | QNX 6.5 toolchain, building, working on the car |
| [docs/WORKFLOW.md](docs/WORKFLOW.md) | Everyday build, install and debug commands |
| [src/README.md](src/README.md) | Which program on the head unit comes from which source files |
| [docs/CAR_INPUTS.md](docs/CAR_INPUTS.md) | Values the code still needs from the car, and how to collect them |
| [docs/ANDROID-AUTO.md](docs/ANDROID-AUTO.md) | Development log of the Android Auto USB and TLS bring-up |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute |

Everything builds with one command and the QNX SDP 6.5.0 toolchain: `python scripts/build_all.py` (add `--install` to
put it on the car and reboot the head unit).

## Credits and license

- Android Auto protocol core and parts of the controller code: **NBT-AAD** by nanaisu
  ([Sq00ky/Supra-iDrive6-Android-Auto](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)).
- The project this fork is based on: [JayJay3071/nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto).
- The CarPlay USB route follows [xcertplay](https://github.com/shilapi/xcertplay).
- Sound > Playback method (F6 for cars with no music on F3): Snaggly
  ([discussion #14](https://github.com/valinet/nbt-aacp/discussions/14)).
- 6WA head-up display mirror: Tobias-vdp-mlm ([discussion #38](https://github.com/valinet/nbt-aacp/discussions/38)).
- From Rainer Tok's (Metsavend) fork ([discussion #56](https://github.com/valinet/nbt-aacp/discussions/56)): the F11
  colour head-up display findings, lane arrows on the 6WA, street names over road numbers, the phone map speed limit
  reader (`nbt_sli.h`) and its signs in the cluster and the head-up displays, and the car's GPS for Android Auto.
- F15 colour head-up display layout: SFGtoha ([PR #10](https://github.com/valinet/nbt-aacp/pull/10)).
- 6WB head-up display mirror: [superfun2k26](https://github.com/superfun2k26).
- 6WB head-up display findings (tx 0, layout 3 with C07, filled arrows in colour 4, no ghost arrow): PCichowczyc
  ([discussion #47](https://github.com/valinet/nbt-aacp/discussions/47)).
- 6WA head-up display distance, unit and street: fskop123-lab ([PR #53](https://github.com/valinet/nbt-aacp/pull/53)).
- Wireless CarPlay over the head unit's own Wi-Fi module, the commands that bring its access point up:
  [Nunovaz9117](https://github.com/Nunovaz9117) ([PR #72](https://github.com/valinet/nbt-aacp/pull/72#issuecomment-7786948043)).
- MINI screen: peppearci ([JayJay #149](https://github.com/JayJay3071/nbt-android-auto/pull/149)).
- Wireless CarPlay test fix: lastcodeb ([JayJay #119](https://github.com/JayJay3071/nbt-android-auto/pull/119)).

Licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE): free for private and other noncommercial use,
**no commercial use**. CarPlay (`nbt_carplay`), the decoder (`nbt_decoder`) and the other files listed in
[NOTICE.md](NOTICE.md#gplv3-parts) are licensed under the [GNU GPL version 3](LICENSE-GPL-3.0.txt). Third-party
notices (Mbed TLS, FFmpeg, lwIP, Monocypher, Dropbear, OpenSSH): [NOTICE.md](NOTICE.md).

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

## Disclaimer and limitation of liability

**Unofficial, experimental project.** This is an independent, non-commercial hobby project. It is not affiliated
with, authorised by, sponsored by or endorsed by BMW AG, Harman, Apple Inc. or Google LLC. BMW, iDrive, CarPlay and
Android Auto are trademarks of their respective owners. References to these names identify the systems with which the
project is intended to interact and do not imply official approval.

For the purposes of this notice, "Software" includes the project's source code, binaries, installers, scripts,
configuration files and accompanying documentation.

**No warranty.** To the maximum extent permitted by applicable law, the Software is provided "AS IS" and "AS AVAILABLE",
without warranties or conditions of any kind, whether express, implied or statutory, including merchantability, fitness
for a particular purpose and non-infringement. No assurance is given that the Software is error-free, secure, reliable
or compatible with any particular vehicle, head unit, firmware version, phone or other equipment, or that it will remain
compatible after updates.

**Installation and use at your own risk.** Obtaining root access and installing, updating, configuring or removing the
Software may modify the head unit beyond its original configuration. These modifications may cause instability, crashes,
loss of functionality, data loss, security vulnerabilities or permanent damage, including an inoperable ("bricked") head
unit. They may also interfere with other vehicle functions, including the reversing camera, park distance control,
displays and audible alerts.

Diagnosis, recovery, reprogramming, repair or replacement may require specialist assistance and involve substantial
costs. Modifications may also affect manufacturer warranty coverage or eligibility for manufacturer-supported service,
subject to applicable law and the relevant warranty terms.

You are responsible for deciding whether to install and use the Software and for taking appropriate precautions for your
particular setup, including backups where available. Installation and use are at your own risk to the extent permitted
by applicable law.

**Limitation of liability.** Subject to the mandatory legal protections below and to the maximum extent permitted by
applicable law, the authors, maintainers, contributors and copyright holders of this project and its upstream components
shall not be liable to you for any claim, damage, loss or expense arising out of or relating to the Software, its
installation, updating, configuration, removal, use or inability to be used, or reliance on its documentation.

This limitation includes direct, indirect, incidental, special and consequential losses; damage to a vehicle, head unit,
phone or other property; diagnosis, recovery, repair, replacement, reprogramming and towing costs; loss of use; and loss
or corruption of data. It applies regardless of the legal basis of the claim, including contract, tort (including
negligence) or otherwise, even if the possibility of such damage has been advised.

**Safety guidance.** Perform installation, updates, configuration and initial testing only while the vehicle is safely
parked. Camera images, displays and parking alerts may be unavailable, delayed or incorrect. Never rely solely on them:
check your surroundings directly and use appropriate precautions when manoeuvring. Do not operate your phone or
configure the Software while driving. If a modification affects safe vehicle operation, have the problem addressed
before driving.

**Legal compliance and third-party terms.** You are responsible for ensuring that your installation and use comply with
applicable laws and any third-party terms that apply to you. This notice does not grant permission to use third-party
proprietary software, services or trademarks beyond the rights otherwise available to you.

**No commitment to support.** Unless required by applicable law or expressly agreed in writing, no author, maintainer or
contributor undertakes to provide support, maintenance, security fixes, bug fixes, updates or continued compatibility.

**Mandatory legal protections.** Nothing in this notice excludes or limits liability for fraud or intentional
misconduct, or any other liability that cannot lawfully be excluded or limited. This includes liability for gross
negligence or death or personal injury where applicable law prohibits its exclusion or limitation. Nothing in this
notice waives any non-waivable statutory rights.

**Applicable licences.** The Software and its components remain subject to their respective licences and third-party
notices. This notice supplements those licences; it does not replace them or impose additional restrictions on the
rights they grant. If there is a conflict, the applicable licence governs the relevant component.
