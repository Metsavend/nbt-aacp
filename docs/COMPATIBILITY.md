# Which cars and NBT versions work

What owners reported, as of 2027-01-02: 230 reports, 213 of them say it works. Yours is missing?
[Add it](https://github.com/valinet/nbt-aacp/discussions/new?category=compatibility-reports), it takes two minutes and helps the
next one.

- [Which NBT do I have?](#which-nbt-do-i-have)
- [By NBT software version](#by-nbt-software-version)
- [NBT software of 2012](#nbt-software-of-2012)
- [Special cases](#special-cases)
- [All reports, by car](#all-reports-by-car)

## Which NBT do I have?

<kbd>MENU</kbd> → **Navigation** → press <kbd>OPTION</kbd> → scroll down → **Navigation system version**. The map's name contains
**NEXT** on an original NBT, and the version looks like `NBT_O16255A`: the two digits after the letter are the year, the next
two the week (2016, week 25). Coding tools call the unit **HU_NBT**.

The car's build year says little: many older cars have newer software from a dealer visit or a swapped unit.

**Not** supported: CIC (iDrive 3), NBT Evo (iDrive 5 and 6), EntryNav and everything later.

## By NBT software version

✅ works · 🟡 works in part

| Year | Version | Works? | Playback method | Seen in |
|---|---|---|---|---|
| 2016 | NBT\_O16255A | ✅ | default | F01, F06, F07, F10, F11, F12, I01, I12 |
| 2016 | NBT\_N16094A | ✅ | default | F01, F06, F11, F30, F32 |
| 2016 | NBT\_M16044A | ✅ | default | F10, F11, F15, F16 |
| 2015 | NBT\_M15392A | ✅ | default | F10, F15, F16, F25, F26, F30 |
| 2015 | NBT\_L15325B | ✅ | default | F10, F11, F25, F26, F85 |
| 2015 | NBT\_L15184A | ✅ | default | F10, F20, F22, F30, F31, F32, F33, F34, F36, F56, F80, F82 |
| 2015 | NBT\_L15181A | ✅ | default | F30 |
| 2015 | NBT\_K15072A | ✅ | default | F01, F10, F11, F20, F26 |
| 2014 | NBT\_L14472A | ✅ | default | F30 |
| 2014 | NBT\_I14472A | ✅ | default | F10, F16, F30, F31, F32, F56 |
| 2014 | NBT\_I14375A | ✅ | default | F10, F15, F20, F30, F31, F56 |
| 2014 | NBT\_I14275A | ✅ | default | F10, F15, F30, F31 |
| 2014 | NBT\_L14275A | ✅ | default | F15, F30 |
| 2014 | NBT\_H14202A | ✅ | default | F15, F16, F25 |
| 2014 | NBT\_H14174A | ✅ | default | F10, F30, F32, F34 |
| 2014 | NBT\_H14163B | ✅ | default | F10, E92 |
| 2014 | NBT\_G14024I | ✅ | default | F10, F22, F26, F30, F32, F34, F35 |
| 2013 | NBT\_B13322A | ✅ | default, **Legacy (F6)** on older builds | F10, F11, F25, F30, F31 |
| 2013 | NBT\_B13222A | ✅ | default | F10 |
| 2013 | NBT\_B13185A | ✅ | default, **Legacy (F6)** on older builds | F10, F11, F20, F30, F31, F32, F34 |
| 2012 | NBT\_D12505I | 🟡 | no music, [update it](#nbt-software-of-2012) | F10, F11, F20, F30 |
| 2012 | NBT\_D12473I | 🟡 | no music, [update it](#nbt-software-of-2012) | F02 |
| 2012 | NBT\_C12341I | 🟡 | no music, [update it](#nbt-software-of-2012) | F10, F31 |
| 2012 | NBT\_A12201I | 🟡 | no music, [update it](#nbt-software-of-2012) | F10 |

Playback method is in Settings > Sound. "default": nobody had to change it. "Legacy (F6)": owners had no music until they did. Builds from
v2026.12.27.174 on play on the default there too. NBT\_J14275A was asked about, but nobody has reported on it yet. One F15
with I14275A has no music on either setting, see [special cases](#special-cases).

## NBT software of 2012

Versions `NBT_A12201I`, `NBT_C12341I`, `NBT_D12473I` and `NBT_D12505I`. Picture, calls, Siri and the navigation voice work, wireless CarPlay
too. Music from the phone doesn't ([discussion 238](https://github.com/valinet/nbt-aacp/discussions/238)): the plug-in plays it through a source called Online Entertainment, and in the
2012 software we took apart (A12201I, C12341I) that source isn't in the program at all. It's there from 2013 on.
With **Install with SRM** it starts on NBT\_C12341I since v2026.12.30.210 ([discussion 278](https://github.com/valinet/nbt-aacp/discussions/278)).

**So update the NBT's own software.** BMW's programming data lists the newer software for the same hardware numbers the first units of July 2012
have. The newest for each car:

| Your car | Newest from BMW |
|---|---|
| F01, F02, F03, F04, F07 | NBT\_O16255A |
| F06, F10, F11, F12, F13, F18 | NBT\_O16255A |
| F20, F21, F30, F31, F35 | NBT\_L15184A |

The oldest one with music in these reports is NBT\_B13185A.

Cars built in 2012 that run newer software:

| Car | Built | NBT version | What the owner says |
|---|---|---|---|
| F31 320d | July 2012 | L15184A | CarPlay and Android Auto with music, cluster and controller. It is the NBT the car was built with ([Ainertas, discussion 255](https://github.com/valinet/nbt-aacp/discussions/255)) |
| F30 320d | 2012 | L15184A | CarPlay and Android Auto with music. Updated from C12341I with E-Sys ([kasaronaldo98-gif, discussion 465](https://github.com/valinet/nbt-aacp/discussions/465)) |
| F30 318d | 2012 | L14275A | Android Auto with music, cluster and controller ([jordan-trahanov, discussion 453](https://github.com/valinet/nbt-aacp/discussions/453)) |
| F31 320d | 2012 | L15184A | CarPlay with music, cable and wireless ([smartfridgee, discussion 400](https://github.com/valinet/nbt-aacp/discussions/400)) |
| F30 320d | 2012 | L15184A | CarPlay with music and the MODE button. Updated from D12505I with E-Sys ([frillhouse, discussion 479](https://github.com/valinet/nbt-aacp/discussions/479)) |
| F10 | September 2012 | G14024I | CarPlay and Android Auto with music ([bartekbilin, discussion 40](https://github.com/valinet/nbt-aacp/discussions/40)) |
| F10 520d | 2012 | O16255A | Android Auto, cable and wireless ([zikson, discussion 141](https://github.com/valinet/nbt-aacp/discussions/141)) |
| F11 530d | 2012 | O16255A | CarPlay with music, cluster and head-up display. Updated from C12341I with E-Sys ([xSwEeTxDx, discussion 559](https://github.com/valinet/nbt-aacp/discussions/559)) |
| F10 528i xDrive | late 2012 | O16255A | Android Auto, controller, cluster and head-up display ([peterpoleshchuk-tech, JayJay #264](https://github.com/JayJay3071/nbt-android-auto/issues/264)) |
| F01 730d | 2012 | O16255A | Android Auto with music ([Alex-9777, discussion 82](https://github.com/valinet/nbt-aacp/discussions/82)) |

Before you do it:

- A dealer can, or a coder who flashes head units with E-Sys and the full BMW data over the network cable. One owner who has done it counts about two
  hours and a power supply of at least 40 A ([Metsavend, discussion 238](https://github.com/valinet/nbt-aacp/discussions/238)).
- Two owners did it themselves with E-Sys 3.30.1, the full BMW data and an ENET cable, and flashed only HU_NBT. The flash itself took 20 to 25 minutes in one
  car and 36 in the other ([kasaronaldo98-gif, discussion 465](https://github.com/valinet/nbt-aacp/discussions/465),
  [frillhouse, discussion 479](https://github.com/valinet/nbt-aacp/discussions/479)). Both write down what they did. It worked in their cars, that's no promise for yours.
- If the flash breaks off, the NBT can be dead. That has happened to people.
- What it leaves in place: one of them still had the old maps, and had to set the coding for CarPlay again. In the other car all other control units kept
  their software. Nobody has reported on SSH access or a map code. Plan on coding (REMOTE_HMI) and the plug-in again, and ask about the map code first.

## Special cases

- **Music refused on newer software.** One X5 F15 of 2014 (NBT\_I14275A) refuses music in the same way
  ([JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203#issuecomment-7889489244)).
- **Australian and Hong Kong cars.** iDrive blacks out apps there outside Park ([discussion 15](https://github.com/valinet/nbt-aacp/discussions/15)).
  The plug-in has itself left out of that since v2026.12.27.174, there is nothing to set. Confirmed in an Australian F15
  ([discussion 320](https://github.com/valinet/nbt-aacp/discussions/320)), F26 and F36, and in an i3 from Hong Kong.
- **Alpine units.** Some F30 and F45 have an NBT made by Alpine (versions ALB095, ALB1166, N135675). They work like the others, for the
  two owners who reported.
- **Rear-seat entertainment.** Leave Playback method on Automatic: Legacy (F6) is one of its sources. One F02 had no music from the
  phone on F6 ([JayJay #73](https://github.com/JayJay3071/nbt-android-auto/issues/73)); on Automatic nobody has reported yet.
- **CarPlay that keeps dropping on the cable.** A short, good cable solves most of them, **Limit supplied power for connected
  device** some more, and on one F10 (NBT\_L15325B) a USB hub was needed too.

## All reports, by car

✅ works · 🟡 works in part · ❌ doesn't work for this owner

"✅ connects" is from the first weeks, when reports didn't always say whether it was CarPlay or Android Auto.

| Car | NBT version | Result | Notes | Report |
|---|---|---|---|---|
| F01 730d | K15072A | ✅ Android Auto |  | [mrangger, discussion 264](https://github.com/valinet/nbt-aacp/discussions/264) |
| F01 740d | N16094A | ✅ CarPlay |  | [JunaidG4, discussion 61](https://github.com/valinet/nbt-aacp/discussions/61) |
| F01 | O16255A | ✅ Android Auto |  | [Alex-9777, discussion 82](https://github.com/valinet/nbt-aacp/discussions/82) |
| F02 730Li | MN-002.255.071 | ✅ CarPlay + Android Auto |  | [BH5HDJ, discussion 542](https://github.com/valinet/nbt-aacp/discussions/542) |
| F02 730Li | – | ✅ connects | no music with rear-seat entertainment | [sssssgwc-code, JayJay #73](https://github.com/JayJay3071/nbt-android-auto/issues/73#issuecomment-7458815652) |
| F06 640d xDrive | N16094A | ✅ CarPlay + Android Auto |  | [lvwonx, discussion 352](https://github.com/valinet/nbt-aacp/discussions/352) |
| F06 640i | O16255A | ✅ CarPlay |  | [FedirYatseta, discussion 77](https://github.com/valinet/nbt-aacp/discussions/77) |
| F06 640d | O16255A | ✅ CarPlay + Android Auto |  | [DejanVukovar, discussion 474](https://github.com/valinet/nbt-aacp/discussions/474) |
| F06 640d xDrive | – | 🟡 CarPlay | wireless only, iDrive doesn't see its USB port | [officialmrpro, discussion 599](https://github.com/valinet/nbt-aacp/discussions/599) |
| F07 530d | 002.020.022 | ✅ CarPlay + Android Auto |  | [f59134792-creator, discussion 431](https://github.com/valinet/nbt-aacp/discussions/431) |
| F07 520d GT | O16255A | ✅ CarPlay |  | [IonutMIC, discussion 163](https://github.com/valinet/nbt-aacp/discussions/163) |
| F07 530d | O16255A | ✅ CarPlay |  | [JerryBorisov, discussion 354](https://github.com/valinet/nbt-aacp/discussions/354) |
| F07 528i GT | – | ✅ CarPlay | wireless | [F07Debug, discussion 585](https://github.com/valinet/nbt-aacp/discussions/585) |
| F10 520d | B13185A | ✅ CarPlay | music on Legacy (F6) | [tofandao-stack, discussion 80](https://github.com/valinet/nbt-aacp/discussions/80) |
| F10 528i | B13222A | ✅ CarPlay |  | [ContiWorkz, discussion 131](https://github.com/valinet/nbt-aacp/discussions/131) |
| F10 535i | B13322A | ✅ CarPlay + Android Auto | music on Legacy (F6) | [t9gueritgug9i, discussion 57](https://github.com/valinet/nbt-aacp/discussions/57) |
| F10 | B13322A | ❌ CarPlay | phone did not connect | [themaario78-cloud, JayJay #230](https://github.com/JayJay3071/nbt-android-auto/issues/230) |
| F10 520d | B13322A | ✅ CarPlay | music on Legacy (F6) | [Cross199104, discussion 303](https://github.com/valinet/nbt-aacp/discussions/303) |
| F10 528i xDrive | C12341I | 🟡 CarPlay | no music, wireless | [alexwafer, discussion 238](https://github.com/valinet/nbt-aacp/discussions/238) |
| F10 525d xDrive | C12341I | 🟡 CarPlay | no music, wireless; starts with SRM since 2026.12.30.210 | [lorent8, discussion 278](https://github.com/valinet/nbt-aacp/discussions/278) |
| F10 520d | C12341I | 🟡 Android Auto | no music; starts since 2026.12.30.210 | [DmZ61, discussion 519](https://github.com/valinet/nbt-aacp/discussions/519) |
| F10 | D12505I | ❌ CarPlay, ❌ Android Auto | nothing opened on 2026.12.25.154; not reported on a newer one | [teodor99-tech, discussion 300](https://github.com/valinet/nbt-aacp/discussions/300) |
| F10 | G14024I | ✅ CarPlay + Android Auto |  | [bartekbilin, discussion 40](https://github.com/valinet/nbt-aacp/discussions/40) |
| F10 520d | G14024I | ✅ Android Auto |  | [cosminr86, discussion 341](https://github.com/valinet/nbt-aacp/discussions/341) |
| F10 | H14163B | ✅ CarPlay |  | [Juliu51, JayJay #170](https://github.com/JayJay3071/nbt-android-auto/issues/170) |
| F10 530d | H14174A | ✅ CarPlay + Android Auto |  | [mr4ka76, discussion 262](https://github.com/valinet/nbt-aacp/discussions/262) |
| F10 535i | I14275A | ✅ CarPlay |  | [Sharkyy27896, discussion 459](https://github.com/valinet/nbt-aacp/discussions/459) |
| F10 528i | I14375A | ✅ CarPlay |  | [realhuseyn, discussion 157](https://github.com/valinet/nbt-aacp/discussions/157) |
| F10 535i | I14472A | ✅ Android Auto, 🟡 CarPlay |  | [Xardly, discussion 41](https://github.com/valinet/nbt-aacp/discussions/41) |
| F10 | K15072A | ✅ connects |  | [papwel, JayJay #105](https://github.com/JayJay3071/nbt-android-auto/issues/105#issuecomment-7633536826) |
| F10 | L15184A | ✅ connects |  | [nusuntcatalin, JayJay #21](https://github.com/JayJay3071/nbt-android-auto/issues/21) |
| F10 520d | L15184A | ✅ Android Auto | cable and wireless | [carlakene, discussion 607](https://github.com/valinet/nbt-aacp/discussions/607) |
| F10 535i | L15325B | ✅ CarPlay | with a USB hub and Limit supplied power | [sukhk527, JayJay #86](https://github.com/JayJay3071/nbt-android-auto/issues/86#issuecomment-7898277947) |
| F10 | M15392A | ✅ CarPlay |  | [Ashraf-S63TU, discussion 79](https://github.com/valinet/nbt-aacp/discussions/79) |
| F10 530d | M16044A | ✅ CarPlay + Android Auto |  | [Schokolade-spec, discussion 222](https://github.com/valinet/nbt-aacp/discussions/222) |
| F10 | O16255A | ✅ CarPlay | cable and wireless | [bralex3399, discussion 207](https://github.com/valinet/nbt-aacp/discussions/207#discussioncomment-20696308) |
| F10 535i xDrive | O16255A | ✅ CarPlay | cable and wireless, maintainer | [ghreyy59, PR 72](https://github.com/valinet/nbt-aacp/pull/72) |
| F10 535ix | O16255A | ✅ Android Auto, ❌ CarPlay |  | [jjjjustas9, discussion 169](https://github.com/valinet/nbt-aacp/discussions/169) |
| F10 535i | O16255A | ✅ CarPlay + Android Auto |  | [voozie-f, discussion 31](https://github.com/valinet/nbt-aacp/discussions/31) |
| F10 520d | O16255A | ✅ Android Auto | cable and wireless | [zikson, discussion 141](https://github.com/valinet/nbt-aacp/discussions/141) |
| F10 520d xDrive | O16255A | ✅ Android Auto |  | [maichaell, discussion 338](https://github.com/valinet/nbt-aacp/discussions/338) |
| F10 535d | O16255A | ✅ CarPlay |  | [jake1tut, discussion 476](https://github.com/valinet/nbt-aacp/discussions/476) |
| F10 520d | O16255A | ✅ Android Auto |  | [bartnovak, discussion 500](https://github.com/valinet/nbt-aacp/discussions/500) |
| F10 550i xDrive | O16255A | ✅ CarPlay |  | [shanyone1x, discussion 549](https://github.com/valinet/nbt-aacp/discussions/549) |
| F10 | – | ✅ connects |  | [Angel-305, JayJay #92](https://github.com/JayJay3071/nbt-android-auto/issues/92) |
| F10 | – | ✅ connects |  | [DogHop, JayJay #31](https://github.com/JayJay3071/nbt-android-auto/issues/31#issuecomment-7470658187) |
| F10 | – | ✅ connects |  | [giginson, JayJay #10](https://github.com/JayJay3071/nbt-android-auto/issues/10#issuecomment-7192890159) |
| F10 | – | ✅ connects |  | [jamillehussain, JayJay #103](https://github.com/JayJay3071/nbt-android-auto/issues/103) |
| F10 | – | ✅ connects |  | [Savchhhukkk, JayJay #87](https://github.com/JayJay3071/nbt-android-auto/issues/87) |
| F10 | – | ✅ connects |  | [sskamboj, JayJay #87](https://github.com/JayJay3071/nbt-android-auto/issues/87#issuecomment-7471900370) |
| F10 | – | ✅ connects |  | [tsgeorge2011-cpu, JayJay #86](https://github.com/JayJay3071/nbt-android-auto/issues/86#issuecomment-7434487953) |
| F10 | – | ✅ connects |  | [yuldoshevislom1, JayJay #93](https://github.com/JayJay3071/nbt-android-auto/issues/93) |
| F10 520i | – | ✅ CarPlay + Android Auto |  | [ntstudioads-source, discussion 422](https://github.com/valinet/nbt-aacp/discussions/422) |
| F10 | – | ✅ CarPlay | wireless | [cFyt, discussion 213](https://github.com/valinet/nbt-aacp/discussions/213) |
| F11 | B13185A | ✅ CarPlay |  | [8pnrpgzjnb-star, JayJay #221](https://github.com/JayJay3071/nbt-android-auto/issues/221) |
| F11 520d | B13185A | ✅ CarPlay | on 2026.12.28.182 | [broekp, discussion 435](https://github.com/valinet/nbt-aacp/discussions/435) |
| F11 530xd | B13322A | ✅ CarPlay | music on Legacy (F6) | [Haluk57200, discussion 96](https://github.com/valinet/nbt-aacp/discussions/96) |
| F11 530d | K15072A | ✅ connects |  | [kjauno, discussion 28](https://github.com/valinet/nbt-aacp/discussions/28) |
| F11 530d | K15072A | ✅ Android Auto | cable | [mikaelbjarnemark-crypto, discussion 392](https://github.com/valinet/nbt-aacp/discussions/392) |
| F11 528i | L15325B | ✅ Android Auto |  | [lucamiani, discussion 393](https://github.com/valinet/nbt-aacp/discussions/393) |
| F11 528i | L15325B | ✅ CarPlay + Android Auto |  | [Eren-bo2, discussion 404](https://github.com/valinet/nbt-aacp/discussions/404) |
| F11 535d | M16044A | ✅ Android Auto |  | [Wykes92, discussion 76](https://github.com/valinet/nbt-aacp/discussions/76) |
| F11 530d | M16044A | ❌ CarPlay | no picture, reported on 20 December | [koolikas, discussion 176](https://github.com/valinet/nbt-aacp/discussions/176) |
| F11 535i xDrive | MN-003.013.001 | ✅ CarPlay + Android Auto |  | [andreywnazimov2, discussion 307](https://github.com/valinet/nbt-aacp/discussions/307) |
| F11 | N16094A | ✅ connects |  | [Kammelleon, JayJay #89](https://github.com/JayJay3071/nbt-android-auto/issues/89) |
| F11 530d | N16094A | ✅ CarPlay |  | [pank3312, discussion 161](https://github.com/valinet/nbt-aacp/discussions/161) |
| F11 520d | O16255A | ✅ CarPlay |  | [4pygp4zmm8-collab, discussion 125](https://github.com/valinet/nbt-aacp/discussions/125) |
| F11 520 | O16255A | 🟡 CarPlay |  | [Ainertas, discussion 135](https://github.com/valinet/nbt-aacp/discussions/135) |
| F11 535i | O16255A | ✅ Android Auto |  | [bmwraceworks-coder, discussion 216](https://github.com/valinet/nbt-aacp/discussions/216) |
| F11 | O16255A | ✅ connects |  | [deimantasc2004, JayJay #58](https://github.com/JayJay3071/nbt-android-auto/issues/58) |
| F11 530xd | O16255A | ✅ Android Auto |  | [harryberlin, discussion 195](https://github.com/valinet/nbt-aacp/discussions/195) |
| F11 530d | O16255A | ✅ CarPlay |  | [lahunou, discussion 211](https://github.com/valinet/nbt-aacp/discussions/211) |
| F11 LCI | O16255A | ✅ CarPlay + Android Auto | cable and wireless | [Metsavend, PR 181](https://github.com/valinet/nbt-aacp/pull/181#issuecomment-7901879294) |
| F11 520d | O16255A | ✅ Android Auto | cable and wireless (the car's own Wi-Fi) | [sokolxrog, discussion 214](https://github.com/valinet/nbt-aacp/discussions/214) |
| F11 535 | O16255A | ✅ CarPlay |  | [Yosemite82, discussion 297](https://github.com/valinet/nbt-aacp/discussions/297) |
| F11 535i | O16255A | ✅ CarPlay | wireless | [samcastello-png, discussion 342](https://github.com/valinet/nbt-aacp/discussions/342) |
| F11 520d | O16255A | ✅ CarPlay + Android Auto |  | [Incoo, discussion 343](https://github.com/valinet/nbt-aacp/discussions/343) |
| F11 | O16255A | ✅ CarPlay |  | [amirldn, discussion 351](https://github.com/valinet/nbt-aacp/discussions/351) |
| F11 520d | O16255A | ✅ CarPlay + Android Auto |  | [alqaddi44-tech, discussion 448](https://github.com/valinet/nbt-aacp/discussions/448) |
| F11 520d | O16255A | 🟡 CarPlay | JayJay3071's version, cable only | [HemnKP, discussion 473](https://github.com/valinet/nbt-aacp/discussions/473) |
| F11 535i | O16255A | ✅ Android Auto | wireless; music stutters now and then | [5lubberdegullion, discussion 492](https://github.com/valinet/nbt-aacp/discussions/492) |
| F11 520d | O16255A | ✅ CarPlay |  | [Hopflnger, discussion 523](https://github.com/valinet/nbt-aacp/discussions/523) |
| F11 520i | O16255A | ✅ Android Auto |  | [Istvan101, discussion 538](https://github.com/valinet/nbt-aacp/discussions/538) |
| F11 530d xDrive | O16255A | ✅ CarPlay |  | [buzzer, discussion 295](https://github.com/valinet/nbt-aacp/discussions/295) |
| F11 535d | O16255A | ✅ CarPlay |  | [michiproep, discussion 427](https://github.com/valinet/nbt-aacp/discussions/427) |
| F11 530d | O16255A | ✅ CarPlay | built in 2012, updated from C12341I | [xSwEeTxDx, discussion 559](https://github.com/valinet/nbt-aacp/discussions/559) |
| F11 M550d | O16255A | ✅ Android Auto | cable and wireless | [Sk4hnt42, discussion 586](https://github.com/valinet/nbt-aacp/discussions/586) |
| F11 | O16255A | ✅ CarPlay | cable and wireless | [bicoven, discussion 604](https://github.com/valinet/nbt-aacp/discussions/604) |
| F11 | – | ✅ connects |  | [hahmed155, JayJay #42](https://github.com/JayJay3071/nbt-android-auto/issues/42) |
| F11 530d | – | ✅ connects |  | [K2xan, discussion 13](https://github.com/valinet/nbt-aacp/discussions/13) |
| F11 | – | ✅ connects |  | [superfun2k26, JayJay #3](https://github.com/JayJay3071/nbt-android-auto/issues/3#issuecomment-6874007607) |
| F11 520d | – | ✅ CarPlay + Android Auto |  | [skdev69-web, discussion 174](https://github.com/valinet/nbt-aacp/discussions/174) |
| F12 640d xDrive | O16255A | ✅ CarPlay + Android Auto |  | [gala2000, discussion 322](https://github.com/valinet/nbt-aacp/discussions/322) |
| F12 M6 | O16255A | ✅ CarPlay |  | [dpoler, discussion 598](https://github.com/valinet/nbt-aacp/discussions/598) |
| F13 640i xDrive | – | ✅ CarPlay |  | [Edo11201, JayJay #165](https://github.com/JayJay3071/nbt-android-auto/issues/165#issuecomment-7847987989) |
| F15 | H14202A | ✅ CarPlay |  | [t0xic-ali3n, discussion 160](https://github.com/valinet/nbt-aacp/discussions/160) |
| F15 40d | I14275A | 🟡 CarPlay | no music | [p4li12-debug, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203#issuecomment-7889489244) |
| F15 | I14375A | ✅ CarPlay |  | [zdendahanzal-cpu, discussion 119](https://github.com/valinet/nbt-aacp/discussions/119) |
| F15 | L14275A | ✅ CarPlay + Android Auto |  | [CichyBobo, discussion 42](https://github.com/valinet/nbt-aacp/discussions/42) |
| F15 | M15392A | ✅ CarPlay |  | [damianbiestek, discussion 196](https://github.com/valinet/nbt-aacp/discussions/196) |
| F15 | M15392A | ✅ CarPlay | cable and wireless | [SFGtoha, PR 198](https://github.com/valinet/nbt-aacp/pull/198) |
| F15 | M15392A | ✅ CarPlay + Android Auto |  | [Tmasianas, discussion 94](https://github.com/valinet/nbt-aacp/discussions/94) |
| F15 | M15392A | ✅ connects |  | [XXXXXXXXXXXXDEADXXXXXXXXX, JayJay #35](https://github.com/JayJay3071/nbt-android-auto/issues/35#issuecomment-7240319408) |
| F15 50i | M15392A | ✅ CarPlay |  | [jamesimre93, discussion 364](https://github.com/valinet/nbt-aacp/discussions/364) |
| F15 | M15392A | ✅ Android Auto |  | [Waelaburezeq, discussion 447](https://github.com/valinet/nbt-aacp/discussions/447) |
| F15 40e | M15392A | ✅ CarPlay | wireless | [Dougal22, discussion 522](https://github.com/valinet/nbt-aacp/discussions/522) |
| F15 | M15392A | ✅ CarPlay |  | [SpeedingGuy, discussion 556](https://github.com/valinet/nbt-aacp/discussions/556) |
| F15 | M16044A | ✅ CarPlay |  | [jpmarine6786, discussion 271](https://github.com/valinet/nbt-aacp/discussions/271) |
| F15 | M16044A | 🟡 connects | connected once, then not again | [mohb12, JayJay #112](https://github.com/JayJay3071/nbt-android-auto/issues/112) |
| F15 30d | M16044A | ✅ Android Auto |  | [steveshallcross, discussion 509](https://github.com/valinet/nbt-aacp/discussions/509) |
| F15 | M16044A | ✅ Android Auto | wireless | [tomyboydiabllo, discussion 525](https://github.com/valinet/nbt-aacp/discussions/525) |
| F15 | – | ✅ connects |  | [adamh-123, JayJay #95](https://github.com/JayJay3071/nbt-android-auto/issues/95) |
| F15 | – | ✅ connects |  | [OrpheeGT, JayJay #8](https://github.com/JayJay3071/nbt-android-auto/issues/8) |
| F15 35d | – | ✅ Android Auto |  | [allastairp-00, discussion 544](https://github.com/valinet/nbt-aacp/discussions/544) |
| F15 35i | – | ✅ CarPlay |  | [EricSongXinLe, discussion 547](https://github.com/valinet/nbt-aacp/discussions/547) |
| F16 | H14202A | ✅ Android Auto |  | [bola980, discussion 78](https://github.com/valinet/nbt-aacp/discussions/78) |
| F16 | I14472A | ✅ Android Auto |  | [liviuaugustin, discussion 193](https://github.com/valinet/nbt-aacp/discussions/193) |
| F16 xDrive40d | M15392A | ✅ Android Auto |  | [ozi-e, discussion 212](https://github.com/valinet/nbt-aacp/discussions/212) |
| F16 xDrive50i | M15392A | ✅ CarPlay |  | [gfurphy-rgb, discussion 610](https://github.com/valinet/nbt-aacp/discussions/610) |
| F16 35i | M16044A | ✅ CarPlay |  | [AndriiBarabash, discussion 433](https://github.com/valinet/nbt-aacp/discussions/433) |
| F16 35i | M16044A | ✅ CarPlay | wireless | [dntnev, discussion 488](https://github.com/valinet/nbt-aacp/discussions/488) |
| F16 | – | ✅ connects |  | [tsgeorge2011-cpu, JayJay #74](https://github.com/JayJay3071/nbt-android-auto/issues/74#issuecomment-7385981748) |
| F16 xDrive40d | – | ✅ Android Auto |  | [oddballza, discussion 596](https://github.com/valinet/nbt-aacp/discussions/596) |
| F18 | – | ✅ connects |  | [mjd7tgb7bd-lgtm, JayJay #42](https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7616968694) |
| F20 116i | B13185A | ✅ CarPlay | on 2026.12.29.199 | [Sjemmy, discussion 475](https://github.com/valinet/nbt-aacp/discussions/475) |
| F20 120d | I14375A | ✅ CarPlay |  | [lcunjak, discussion 270](https://github.com/valinet/nbt-aacp/discussions/270) |
| F20 | K15072A | ❌ CarPlay | connection drops | [rpan6261357, JayJay #162](https://github.com/JayJay3071/nbt-android-auto/issues/162) |
| F20 116i | L15184A | ✅ connects | wireless; the cable failed in an early version | [lastcodeb, discussion 158](https://github.com/valinet/nbt-aacp/discussions/158) |
| F20 | L15184A | ✅ connects |  | [wesknapp, JayJay #91](https://github.com/JayJay3071/nbt-android-auto/issues/91) |
| F20 M135i xDrive | L15184A | ✅ CarPlay |  | [fz64tk6yw8-tech, discussion 332](https://github.com/valinet/nbt-aacp/discussions/332) |
| F20 M135i | L15184A | ✅ CarPlay | wireless | [drckone, discussion 376](https://github.com/valinet/nbt-aacp/discussions/376) |
| F20 | – | ✅ CarPlay |  | [debernardisluca, JayJay #173](https://github.com/JayJay3071/nbt-android-auto/issues/173) |
| F20 | – | ✅ connects |  | [JVGomesBR, JayJay #72](https://github.com/JayJay3071/nbt-android-auto/issues/72) |
| F20 | – | ✅ connects |  | [lapactm, JayJay #116](https://github.com/JayJay3071/nbt-android-auto/issues/116) |
| F22 M235i | G14024I | ✅ CarPlay |  | [mwPandoraid, discussion 381](https://github.com/valinet/nbt-aacp/discussions/381) |
| F22 M235i | L15184A | ✅ CarPlay |  | [dillonwade04, discussion 145](https://github.com/valinet/nbt-aacp/discussions/145) |
| F22 M235i | L15184A | ✅ CarPlay | cable and wireless | [leonardg162-oss, discussion 164](https://github.com/valinet/nbt-aacp/discussions/164#discussioncomment-20662686) |
| F25 20d | B13322A | ✅ CarPlay |  | [mek4n, discussion 573](https://github.com/valinet/nbt-aacp/discussions/573) |
| F25 | H14202A | ✅ Android Auto |  | [CamelotActual, discussion 461](https://github.com/valinet/nbt-aacp/discussions/461) |
| F25 | HN-003.255.080 | ✅ CarPlay | music on Legacy (F6) | [bforecast, discussion 166](https://github.com/valinet/nbt-aacp/discussions/166) |
| F25 | L15325B | ✅ Android Auto |  | [miroskey, discussion 200](https://github.com/valinet/nbt-aacp/discussions/200) |
| F25 | M15392A | ✅ CarPlay + Android Auto |  | [GeorJon4, discussion 122](https://github.com/valinet/nbt-aacp/discussions/122) |
| F25 | M15392A | ✅ CarPlay |  | [mmsa-tech, discussion 67](https://github.com/valinet/nbt-aacp/discussions/67) |
| F25 | M15392A | ✅ Android Auto | cable and wireless | [pienaarkoot, discussion 336](https://github.com/valinet/nbt-aacp/discussions/336) |
| F25 | M15392A | ✅ CarPlay | wireless (the car's own Wi-Fi) | [z8ry6rwhrp-cpu, discussion 533](https://github.com/valinet/nbt-aacp/discussions/533) |
| F25 | M15392A | ✅ CarPlay | cable and wireless; arrows since 2026.12.28.182 | [CarlosL928, discussion 441](https://github.com/valinet/nbt-aacp/discussions/441) |
| F25 xDrive20d | M15392A | ✅ CarPlay |  | [lokibrr, discussion 571](https://github.com/valinet/nbt-aacp/discussions/571) |
| F26 | G14024I | ✅ CarPlay | wireless (the car's own Wi-Fi) | [angelomneves-ops, discussion 440](https://github.com/valinet/nbt-aacp/discussions/440) |
| F26 | K15072A | ✅ Android Auto | controller tilt left / right not seen | [mihaianon00, JayJay #274](https://github.com/JayJay3071/nbt-android-auto/issues/274) |
| F26 | L15325B | ✅ Android Auto |  | [naydenov1122-cmd, JayJay #226](https://github.com/JayJay3071/nbt-android-auto/issues/226) |
| F26 | M15392A | ✅ CarPlay + Android Auto | Australian car: picture also outside Park since 2026.12.27.174 | [luvaofcarz, discussion 15](https://github.com/valinet/nbt-aacp/discussions/15#discussioncomment-20499224) |
| F30 328i | ALB1166 (Alpine) | ✅ CarPlay |  | [Madq92, discussion 218](https://github.com/valinet/nbt-aacp/discussions/218) |
| F30 328i | B13185A | ✅ CarPlay | music on Legacy (F6); wireless | [znaximus, discussion 156](https://github.com/valinet/nbt-aacp/discussions/156) |
| F30 328i | B13185A | ✅ CarPlay | on 2026.12.27.174 | [pranelio, discussion 421](https://github.com/valinet/nbt-aacp/discussions/421) |
| F30 335d | B13322A | 🟡 CarPlay | no music on the default setting | [joshparker0, discussion 228](https://github.com/valinet/nbt-aacp/discussions/228) |
| F30 328i | B13322A | ✅ CarPlay | music on Legacy (F6) | [lukkrudog, discussion 45](https://github.com/valinet/nbt-aacp/discussions/45) |
| F30 320i | G14024I | ✅ CarPlay |  | [danielm52778, discussion 486](https://github.com/valinet/nbt-aacp/discussions/486) |
| F30 328i xDrive | G14024I | ✅ CarPlay | wireless | [Corkedstew22, discussion 543](https://github.com/valinet/nbt-aacp/discussions/543) |
| F30 318d | H14174A | ✅ CarPlay |  | [kitiviti, discussion 159](https://github.com/valinet/nbt-aacp/discussions/159) |
| F30 320d | I14275A | ✅ CarPlay + Android Auto |  | [dangamd, discussion 46](https://github.com/valinet/nbt-aacp/discussions/46) |
| F30 320i | I14375A | ✅ CarPlay + Android Auto |  | [Im2rnado, discussion 197](https://github.com/valinet/nbt-aacp/discussions/197) |
| F30 320d | I14472A | ✅ CarPlay |  | [saroff03, discussion 380](https://github.com/valinet/nbt-aacp/discussions/380) |
| F30 318d | L14275A | ✅ Android Auto |  | [jordan-trahanov, discussion 453](https://github.com/valinet/nbt-aacp/discussions/453) |
| F30 | L14472A | ✅ connects |  | [Qnos299, JayJay #34](https://github.com/JayJay3071/nbt-android-auto/issues/34) |
| F30 ActiveHybrid 3 | L15181A | ✅ CarPlay | wireless | [GhostyUte, discussion 241](https://github.com/valinet/nbt-aacp/discussions/241) |
| F30 320d | L15184A | ✅ CarPlay + Android Auto | updated from C12341I | [kasaronaldo98-gif, discussion 465](https://github.com/valinet/nbt-aacp/discussions/465) |
| F30 320d | L15184A | ✅ CarPlay | updated from D12505I | [frillhouse, discussion 479](https://github.com/valinet/nbt-aacp/discussions/479) |
| F30 318d | L15184A | ✅ CarPlay |  | [petarporov, discussion 502](https://github.com/valinet/nbt-aacp/discussions/502) |
| F30 335i | L15184A | ✅ CarPlay + Android Auto | NBT put in later; cable and wireless | [APowerC, discussion 565](https://github.com/valinet/nbt-aacp/discussions/565) |
| F30 320d | M15392A | ✅ CarPlay |  | [mvtthewx, discussion 323](https://github.com/valinet/nbt-aacp/discussions/323) |
| F30 320d | N16094A | ✅ CarPlay | NBT put in later | [Nuke83, discussion 449](https://github.com/valinet/nbt-aacp/discussions/449) |
| F30 | – | ✅ connects |  | [BMWF30CXX, JayJay #14](https://github.com/JayJay3071/nbt-android-auto/issues/14#issuecomment-7227314085) |
| F30 | – | ✅ connects |  | [Nunovaz9117, JayJay #113](https://github.com/JayJay3071/nbt-android-auto/issues/113) |
| F30 320d | – | ✅ CarPlay, 🟡 Android Auto |  | [Snaggly, discussion 14](https://github.com/valinet/nbt-aacp/discussions/14) |
| F30 | – | ✅ CarPlay | wireless (the car's own Wi-Fi) | [codyyes1, discussion 285](https://github.com/valinet/nbt-aacp/discussions/285) |
| F30 328i | – | ✅ CarPlay | wireless | [ozicoins, discussion 123](https://github.com/valinet/nbt-aacp/discussions/123) |
| F31 | B13185A | ✅ connects | music on Legacy (F6) | [29rsvkxvtr-eng, JayJay #134](https://github.com/JayJay3071/nbt-android-auto/issues/134) |
| F31 | B13185A | ✅ CarPlay | music on Legacy (F6); cable and wireless | [logisk, discussion 164](https://github.com/valinet/nbt-aacp/discussions/164) |
| F31 330d | B13322A | ✅ Android Auto | on 2026.12.29.199 | [mortaljinx, discussion 481](https://github.com/valinet/nbt-aacp/discussions/481) |
| F31 | C12341I | 🟡 CarPlay | no music; controller only after a change by hand | [Aleksandar30, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203) |
| F31 320d | C12341I | 🟡 CarPlay | no music; controller only after a change by hand | [Djanlu90, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203) |
| F31 318d | C12341I | 🟡 CarPlay | controller only after a change by hand | [riccardobaccarani, discussion 252](https://github.com/valinet/nbt-aacp/discussions/252) |
| F31 318d | C12341I | 🟡 CarPlay | no music | [roybreaker, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203) |
| F31 330d | I14275A | ✅ CarPlay |  | [kubas1447-lgtm, discussion 150](https://github.com/valinet/nbt-aacp/discussions/150) |
| F31 335d | I14375A | ✅ Android Auto |  | [CyberWingnut, discussion 208](https://github.com/valinet/nbt-aacp/discussions/208) |
| F31 316i | I14472A | ✅ CarPlay |  | [Eldiquediaz, discussion 390](https://github.com/valinet/nbt-aacp/discussions/390) |
| F31 320d | L15184A | ✅ CarPlay + Android Auto |  | [Ainertas, discussion 255](https://github.com/valinet/nbt-aacp/discussions/255) |
| F31 | L15184A | ✅ connects |  | [davkav, JayJay #131](https://github.com/JayJay3071/nbt-android-auto/issues/131) |
| F31 320d | L15184A | ✅ CarPlay + Android Auto |  | [djjc5wkztb-hash, discussion 126](https://github.com/valinet/nbt-aacp/discussions/126) |
| F31 320d | L15184A | ✅ CarPlay | cable and wireless | [smartfridgee, discussion 400](https://github.com/valinet/nbt-aacp/discussions/400) |
| F31 318d | L15184A | ✅ Android Auto |  | [McFly126, discussion 491](https://github.com/valinet/nbt-aacp/discussions/491) |
| F31 | – | ✅ connects |  | [aurimelisltu, discussion 16](https://github.com/valinet/nbt-aacp/discussions/16) |
| F31 | – | ✅ connects |  | [radoslaw-gasior1, JayJay #41](https://github.com/JayJay3071/nbt-android-auto/issues/41) |
| F31 | – | ✅ connects |  | [Tdtype, JayJay #67](https://github.com/JayJay3071/nbt-android-auto/issues/67) |
| F31 | – | ✅ CarPlay | wireless | [TheOnePom, discussion 603](https://github.com/valinet/nbt-aacp/discussions/603) |
| F32 435i xDrive | B13185A | ✅ CarPlay | music on Legacy (F6) | [alexander-avlichev, discussion 45](https://github.com/valinet/nbt-aacp/discussions/45#discussioncomment-20630593) |
| F32 | G14024I | ✅ connects |  | [clausssik, JayJay #111](https://github.com/JayJay3071/nbt-android-auto/issues/111) |
| F32 435i | G14024I | ✅ CarPlay |  | [Dess1e, discussion 240](https://github.com/valinet/nbt-aacp/discussions/240) |
| F32 435i | H14174A | ✅ CarPlay + Android Auto |  | [Mbowes2, discussion 253](https://github.com/valinet/nbt-aacp/discussions/253) |
| F32 | I14472A | ✅ connects |  | [ranmal07, JayJay #99](https://github.com/JayJay3071/nbt-android-auto/issues/99) |
| F32 435i xDrive | L15184A | ✅ CarPlay | wireless | [vmcvlad, discussion 561](https://github.com/valinet/nbt-aacp/discussions/561) |
| F32 429d | N16094A | ✅ CarPlay | cable and wireless | [coveryshoes, discussion 355](https://github.com/valinet/nbt-aacp/discussions/355) |
| F33 420d | L15184A | ✅ CarPlay + Android Auto |  | [BunyaminArslanPXL, discussion 265](https://github.com/valinet/nbt-aacp/discussions/265) |
| F34 328i | B13185A | ✅ CarPlay | wireless, on 2026.12.27.174 | [tkachouk, discussion 420](https://github.com/valinet/nbt-aacp/discussions/420) |
| F34 330d | G14024I | ✅ Android Auto |  | [BainHAMMER, discussion 68](https://github.com/valinet/nbt-aacp/discussions/68) |
| F34 335i | H14174A | ✅ CarPlay + Android Auto |  | [mateiux, discussion 541](https://github.com/valinet/nbt-aacp/discussions/541) |
| F34 320d | L15184A | ✅ Android Auto |  | [LaMD97, discussion 451](https://github.com/valinet/nbt-aacp/discussions/451) |
| F34 320i | L15184A | ✅ CarPlay | cable and wireless | [Flixo1991, discussion 594](https://github.com/valinet/nbt-aacp/discussions/594) |
| F34 | – | ✅ CarPlay + Android Auto |  | [nickgzz, JayJay #51](https://github.com/JayJay3071/nbt-android-auto/issues/51#issuecomment-7598004769) |
| F35 | G14024I | ✅ connects |  | [xchf6666-hub, JayJay #56](https://github.com/JayJay3071/nbt-android-auto/issues/56) |
| F35 | – | ✅ connects |  | [CometDream0612, JayJay #43](https://github.com/JayJay3071/nbt-android-auto/issues/43) |
| F36 428i | L15184A | ✅ connects | Australian car: picture also outside Park since 2026.12.27.174 | [lxfhfut, discussion 15](https://github.com/valinet/nbt-aacp/discussions/15) |
| F36 | – | ✅ connects |  | [kakarotblue, JayJay #42](https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7312663661) |
| F45 218i | N135675 (Alpine) | ✅ Android Auto |  | [LowriderGTS, discussion 219](https://github.com/valinet/nbt-aacp/discussions/219) |
| F56 Cooper S | I14375A | ✅ Android Auto | 6WB put in later | [ErnestTu, discussion 531](https://github.com/valinet/nbt-aacp/discussions/531) |
| F56 Cooper | I14472A | ✅ Android Auto |  | [kaiserdj, discussion 258](https://github.com/valinet/nbt-aacp/discussions/258) |
| F56 JCW | L15184A | ✅ CarPlay + Android Auto |  | [hanupwerkes-dev, discussion 277](https://github.com/valinet/nbt-aacp/discussions/277) |
| F56 Cooper S | L15184A | ✅ Android Auto |  | [Loic-Besac, discussion 512](https://github.com/valinet/nbt-aacp/discussions/512) |
| F56 JCW | L15184A | ✅ Android Auto |  | [CraigRigby, discussion 570](https://github.com/valinet/nbt-aacp/discussions/570) |
| F80 M3 | L15184A | ✅ CarPlay | Australian car: picture also outside Park, driven with a test build | [mwgaming27, discussion 60](https://github.com/valinet/nbt-aacp/discussions/60) |
| F80 M3 | – | ✅ CarPlay + Android Auto |  | [gotalittlesoul, JayJay #97](https://github.com/JayJay3071/nbt-android-auto/issues/97) |
| F82 | L15184A | ✅ Android Auto |  | [Deadlesszombie, discussion 70](https://github.com/valinet/nbt-aacp/discussions/70) |
| F82 M4 | L15184A | ✅ Android Auto |  | [LonerFrancesco00, discussion 280](https://github.com/valinet/nbt-aacp/discussions/280) |
| F85 X5 M | L15325B | ✅ CarPlay |  | [danBahnareanu, JayJay #216](https://github.com/JayJay3071/nbt-android-auto/issues/216) |
| I01 i3 | O16255A | ✅ CarPlay |  | [cosminradu01, discussion 274](https://github.com/valinet/nbt-aacp/discussions/274) |
| I01 i3 | O16255A | ✅ CarPlay | Hong Kong car: picture also outside Park since 2026.12.27.174 | [welcomec, discussion 15](https://github.com/valinet/nbt-aacp/discussions/15#discussioncomment-20651792) |
| I12 i8 | O16255A | ✅ Android Auto |  | [Gust7T9, discussion 358](https://github.com/valinet/nbt-aacp/discussions/358) |
| I12 i8 | O16255A | ✅ Android Auto |  | [enginerded, discussion 409](https://github.com/valinet/nbt-aacp/discussions/409) |
| I12 i8 | – | ✅ CarPlay + Android Auto |  | [b25869b25869, discussion 611](https://github.com/valinet/nbt-aacp/discussions/611) |
| E92 335i | H14163B | ✅ CarPlay | NBT put in later | [Rook-pro, discussion 555](https://github.com/valinet/nbt-aacp/discussions/555) |
