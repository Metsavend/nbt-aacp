# Which cars and NBT versions work

What owners reported, as of 2026-12-24: 133 reports, 118 of them say it works. Yours is missing?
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
| 2016 | NBT\_O16255A | ✅ | default | F01, F06, F07, F10, F11, I01 |
| 2016 | NBT\_N16094A | ✅ | default | F01, F11 |
| 2016 | NBT\_M16044A | ✅ | default | F10, F11, F15 |
| 2015 | NBT\_M15392A | ✅ | default | F10, F15, F16, F25, F26 |
| 2015 | NBT\_L15325B | ✅ | default | F10, F25, F26, F85 |
| 2015 | NBT\_L15184A | ✅ | default | F10, F20, F22, F30, F31, F33, F36, F56, F80, F82 |
| 2015 | NBT\_L15181A | ✅ | default | F30 |
| 2015 | NBT\_K15072A | ✅ | default | F01, F10, F11, F20, F26 |
| 2014 | NBT\_L14472A | ✅ | default | F30 |
| 2014 | NBT\_I14472A | ✅ | default | F10, F16, F32, F56 |
| 2014 | NBT\_I14375A | ✅ | default | F10, F15, F20, F30, F31 |
| 2014 | NBT\_I14275A | ✅ | default | F30, F31 |
| 2014 | NBT\_L14275A | ✅ | default | F15 |
| 2014 | NBT\_H14202A | ✅ | default | F15, F16 |
| 2014 | NBT\_H14174A | ✅ | default | F10, F30, F32 |
| 2014 | NBT\_H14163B | ✅ | default | F10 |
| 2014 | NBT\_G14024I | ✅ | default | F10, F32, F34, F35 |
| 2013 | NBT\_B13322A | ✅ | default, **Legacy (F6)** on older builds | F10, F11, F30 |
| 2013 | NBT\_B13222A | ✅ | default | F10 |
| 2013 | NBT\_B13185A | ✅ | default, **Legacy (F6)** on older builds | F10, F11, F30, F31, F32 |
| 2012 | NBT\_D12505I | 🟡 | no music, [update it](#nbt-software-of-2012) | F11, F20, F30 |
| 2012 | NBT\_D12473I | 🟡 | no music, [update it](#nbt-software-of-2012) | F02 |
| 2012 | NBT\_C12341I | 🟡 | no music, [update it](#nbt-software-of-2012) | F10, F31 |
| 2012 | NBT\_A12201I | 🟡 | no music, [update it](#nbt-software-of-2012) | F10 |

Playback method is in Settings > Sound. "default": nobody had to change it. "Legacy (F6)": owners had no music until they did. Builds from
v2026.12.27.174 on play on the default there too. NBT\_J14275A was asked about, but nobody has reported on it yet.

## NBT software of 2012

Versions `NBT_A12201I`, `NBT_C12341I`, `NBT_D12473I` and `NBT_D12505I`. Picture, calls, Siri and the navigation voice work, wireless CarPlay
too. Music from the phone doesn't ([discussion 238](https://github.com/valinet/nbt-aacp/discussions/238)): the plug-in plays it through a source called Online Entertainment, and in the
2012 software we took apart (A12201I, C12341I) that source isn't in the program at all. It's there from 2013 on.
On one F10 the plug-in didn't start at all ([discussion 279](https://github.com/valinet/nbt-aacp/discussions/279)).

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
| F31 320d | 2012 | L15184A | CarPlay with music, cable and wireless ([smartfridgee, discussion 400](https://github.com/valinet/nbt-aacp/discussions/400)) |
| F30 320d | 2012 | L15184A | CarPlay with music and the MODE button. Updated from D12505I with E-Sys ([frillhouse, discussion 465](https://github.com/valinet/nbt-aacp/discussions/465)) |
| F10 | September 2012 | G14024I | CarPlay and Android Auto with music ([bartekbilin, discussion 40](https://github.com/valinet/nbt-aacp/discussions/40)) |
| F10 520d | 2012 | O16255A | Android Auto, cable and wireless ([zikson, discussion 141](https://github.com/valinet/nbt-aacp/discussions/141)) |
| F10 528i xDrive | late 2012 | O16255A | Android Auto, controller, cluster and head-up display ([peterpoleshchuk-tech, JayJay #264](https://github.com/JayJay3071/nbt-android-auto/issues/264)) |
| F01 730d | 2012 | O16255A | Android Auto with music ([Alex-9777, discussion 82](https://github.com/valinet/nbt-aacp/discussions/82)) |

Before you do it:

- A dealer can, or a coder who flashes head units with E-Sys and the full BMW data over the network cable. One owner who has done it counts about two
  hours and a power supply of at least 40 A ([Metsavend, discussion 238](https://github.com/valinet/nbt-aacp/discussions/238)).
- If the flash breaks off, the NBT can be dead. That has happened to people.
- Nobody has reported what a flash leaves in place. Plan on SSH access, coding (REMOTE_HMI) and the plug-in again, and ask
  about the map code first.

## Special cases

- **Music refused on newer software.** One X5 F15 of 2014, version not known, refuses music in the same way
  ([JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203#issuecomment-7889489244)).
- **Australian and Hong Kong cars.** iDrive blacks out apps there outside Park ([discussion 15](https://github.com/valinet/nbt-aacp/discussions/15)).
  The plug-in has itself left out of that, there is nothing to set. An Australian F15 was driven with the checkbox that did it
  before ([discussion 320](https://github.com/valinet/nbt-aacp/discussions/320)); without the checkbox nobody has yet.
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
| F02 730Li | – | ✅ connects | no music with rear-seat entertainment | [sssssgwc-code, JayJay #73](https://github.com/JayJay3071/nbt-android-auto/issues/73#issuecomment-7458815652) |
| F06 640i | O16255A | ✅ CarPlay |  | [FedirYatseta, discussion 77](https://github.com/valinet/nbt-aacp/discussions/77) |
| F07 520d GT | O16255A | ✅ CarPlay |  | [IonutMIC, discussion 163](https://github.com/valinet/nbt-aacp/discussions/163) |
| F10 520d | B13185A | ✅ CarPlay | music on Legacy (F6) | [tofandao-stack, discussion 80](https://github.com/valinet/nbt-aacp/discussions/80) |
| F10 528i | B13222A | ✅ CarPlay |  | [ContiWorkz, discussion 131](https://github.com/valinet/nbt-aacp/discussions/131) |
| F10 535i | B13322A | ✅ CarPlay + Android Auto | music on Legacy (F6) | [t9gueritgug9i, discussion 57](https://github.com/valinet/nbt-aacp/discussions/57) |
| F10 | B13322A | ❌ CarPlay | phone did not connect | [themaario78-cloud, JayJay #230](https://github.com/JayJay3071/nbt-android-auto/issues/230) |
| F10 528i xDrive | C12341I | 🟡 CarPlay | no music, wireless | [alexwafer, discussion 238](https://github.com/valinet/nbt-aacp/discussions/238) |
| F10 525d xDrive | C12341I | ❌ CarPlay | does not start | [lorent8, discussion 279](https://github.com/valinet/nbt-aacp/discussions/279) |
| F10 | G14024I | ✅ CarPlay + Android Auto |  | [bartekbilin, discussion 40](https://github.com/valinet/nbt-aacp/discussions/40) |
| F10 | H14163B | ✅ CarPlay |  | [Juliu51, JayJay #170](https://github.com/JayJay3071/nbt-android-auto/issues/170) |
| F10 530d | H14174A | ✅ CarPlay + Android Auto |  | [mr4ka76, discussion 262](https://github.com/valinet/nbt-aacp/discussions/262) |
| F10 528i | I14375A | ✅ CarPlay |  | [realhuseyn, discussion 157](https://github.com/valinet/nbt-aacp/discussions/157) |
| F10 535i | I14472A | ✅ Android Auto, 🟡 CarPlay |  | [Xardly, discussion 41](https://github.com/valinet/nbt-aacp/discussions/41) |
| F10 | K15072A | ✅ connects |  | [papwel, JayJay #105](https://github.com/JayJay3071/nbt-android-auto/issues/105#issuecomment-7633536826) |
| F10 | L15184A | ✅ connects |  | [nusuntcatalin, JayJay #21](https://github.com/JayJay3071/nbt-android-auto/issues/21) |
| F10 535i | L15325B | ✅ CarPlay | with a USB hub and Limit supplied power | [sukhk527, JayJay #86](https://github.com/JayJay3071/nbt-android-auto/issues/86#issuecomment-7898277947) |
| F10 | M15392A | ✅ CarPlay |  | [Ashraf-S63TU, discussion 79](https://github.com/valinet/nbt-aacp/discussions/79) |
| F10 530d | M16044A | ✅ CarPlay + Android Auto |  | [Schokolade-spec, discussion 222](https://github.com/valinet/nbt-aacp/discussions/222) |
| F10 | O16255A | ✅ CarPlay | cable and wireless | [bralex3399, discussion 207](https://github.com/valinet/nbt-aacp/discussions/207#discussioncomment-20696308) |
| F10 535i xDrive | O16255A | ✅ CarPlay | cable and wireless, maintainer | [ghreyy59, PR 72](https://github.com/valinet/nbt-aacp/pull/72) |
| F10 535ix | O16255A | ✅ Android Auto, ❌ CarPlay |  | [jjjjustas9, discussion 169](https://github.com/valinet/nbt-aacp/discussions/169) |
| F10 535i | O16255A | ✅ CarPlay + Android Auto |  | [voozie-f, discussion 31](https://github.com/valinet/nbt-aacp/discussions/31) |
| F10 520d | O16255A | ✅ Android Auto | cable and wireless | [zikson, discussion 141](https://github.com/valinet/nbt-aacp/discussions/141) |
| F10 | – | ✅ connects |  | [Angel-305, JayJay #92](https://github.com/JayJay3071/nbt-android-auto/issues/92) |
| F10 | – | ✅ connects |  | [DogHop, JayJay #31](https://github.com/JayJay3071/nbt-android-auto/issues/31#issuecomment-7470658187) |
| F10 | – | ✅ connects |  | [giginson, JayJay #10](https://github.com/JayJay3071/nbt-android-auto/issues/10#issuecomment-7192890159) |
| F10 | – | ✅ connects |  | [jamillehussain, JayJay #103](https://github.com/JayJay3071/nbt-android-auto/issues/103) |
| F10 | – | ✅ connects |  | [Savchhhukkk, JayJay #87](https://github.com/JayJay3071/nbt-android-auto/issues/87) |
| F10 | – | ✅ connects |  | [sskamboj, JayJay #87](https://github.com/JayJay3071/nbt-android-auto/issues/87#issuecomment-7471900370) |
| F10 | – | ✅ connects |  | [tsgeorge2011-cpu, JayJay #86](https://github.com/JayJay3071/nbt-android-auto/issues/86#issuecomment-7434487953) |
| F10 | – | ✅ connects |  | [yuldoshevislom1, JayJay #93](https://github.com/JayJay3071/nbt-android-auto/issues/93) |
| F11 | B13185A | ✅ CarPlay |  | [8pnrpgzjnb-star, JayJay #221](https://github.com/JayJay3071/nbt-android-auto/issues/221) |
| F11 530xd | B13322A | ✅ CarPlay | music on Legacy (F6) | [Haluk57200, discussion 96](https://github.com/valinet/nbt-aacp/discussions/96) |
| F11 530d | K15072A | ✅ connects |  | [kjauno, discussion 28](https://github.com/valinet/nbt-aacp/discussions/28) |
| F11 535d | M16044A | ✅ Android Auto |  | [Wykes92, discussion 76](https://github.com/valinet/nbt-aacp/discussions/76) |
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
| F11 | – | ✅ connects |  | [hahmed155, JayJay #42](https://github.com/JayJay3071/nbt-android-auto/issues/42) |
| F11 530d | – | ✅ connects |  | [K2xan, discussion 13](https://github.com/valinet/nbt-aacp/discussions/13) |
| F11 | – | ✅ connects |  | [superfun2k26, JayJay #3](https://github.com/JayJay3071/nbt-android-auto/issues/3#issuecomment-6874007607) |
| F13 640i xDrive | – | ✅ CarPlay |  | [Edo11201, JayJay #165](https://github.com/JayJay3071/nbt-android-auto/issues/165#issuecomment-7847987989) |
| F15 | H14202A | ✅ CarPlay |  | [t0xic-ali3n, discussion 160](https://github.com/valinet/nbt-aacp/discussions/160) |
| F15 | I14375A | ✅ CarPlay |  | [zdendahanzal-cpu, discussion 119](https://github.com/valinet/nbt-aacp/discussions/119) |
| F15 | L14275A | ✅ CarPlay + Android Auto |  | [CichyBobo, discussion 42](https://github.com/valinet/nbt-aacp/discussions/42) |
| F15 | M15392A | ✅ CarPlay |  | [damianbiestek, discussion 196](https://github.com/valinet/nbt-aacp/discussions/196) |
| F15 | M15392A | ✅ CarPlay | cable and wireless | [SFGtoha, PR 198](https://github.com/valinet/nbt-aacp/pull/198) |
| F15 | M15392A | ✅ CarPlay + Android Auto |  | [Tmasianas, discussion 94](https://github.com/valinet/nbt-aacp/discussions/94) |
| F15 | M15392A | ✅ connects |  | [XXXXXXXXXXXXDEADXXXXXXXXX, JayJay #35](https://github.com/JayJay3071/nbt-android-auto/issues/35#issuecomment-7240319408) |
| F15 | M16044A | ✅ CarPlay |  | [jpmarine6786, discussion 271](https://github.com/valinet/nbt-aacp/discussions/271) |
| F15 | M16044A | 🟡 connects | connected once, then not again | [mohb12, JayJay #112](https://github.com/JayJay3071/nbt-android-auto/issues/112) |
| F15 | – | ✅ connects |  | [adamh-123, JayJay #95](https://github.com/JayJay3071/nbt-android-auto/issues/95) |
| F15 | – | ✅ connects |  | [OrpheeGT, JayJay #8](https://github.com/JayJay3071/nbt-android-auto/issues/8) |
| F15 40d | – | 🟡 CarPlay | no music | [p4li12-debug, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203#issuecomment-7889489244) |
| F16 | H14202A | ✅ Android Auto |  | [bola980, discussion 78](https://github.com/valinet/nbt-aacp/discussions/78) |
| F16 | I14472A | ✅ Android Auto |  | [liviuaugustin, discussion 193](https://github.com/valinet/nbt-aacp/discussions/193) |
| F16 xDrive40d | M15392A | ✅ Android Auto |  | [ozi-e, discussion 212](https://github.com/valinet/nbt-aacp/discussions/212) |
| F16 | – | ✅ connects |  | [tsgeorge2011-cpu, JayJay #74](https://github.com/JayJay3071/nbt-android-auto/issues/74#issuecomment-7385981748) |
| F18 | – | ✅ connects |  | [mjd7tgb7bd-lgtm, JayJay #42](https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7616968694) |
| F20 120d | I14375A | ✅ CarPlay |  | [lcunjak, discussion 270](https://github.com/valinet/nbt-aacp/discussions/270) |
| F20 | K15072A | ❌ CarPlay | connection drops | [rpan6261357, JayJay #162](https://github.com/JayJay3071/nbt-android-auto/issues/162) |
| F20 116i | L15184A | ✅ connects | wireless; the cable failed in an early version | [lastcodeb, discussion 158](https://github.com/valinet/nbt-aacp/discussions/158) |
| F20 | L15184A | ✅ connects |  | [wesknapp, JayJay #91](https://github.com/JayJay3071/nbt-android-auto/issues/91) |
| F20 | – | ✅ CarPlay |  | [debernardisluca, JayJay #173](https://github.com/JayJay3071/nbt-android-auto/issues/173) |
| F20 | – | ✅ connects |  | [JVGomesBR, JayJay #72](https://github.com/JayJay3071/nbt-android-auto/issues/72) |
| F20 | – | ✅ connects |  | [lapactm, JayJay #116](https://github.com/JayJay3071/nbt-android-auto/issues/116) |
| F22 M235i | L15184A | ✅ CarPlay |  | [dillonwade04, discussion 145](https://github.com/valinet/nbt-aacp/discussions/145) |
| F22 M235i | L15184A | ✅ CarPlay | cable and wireless | [leonardg162-oss, discussion 164](https://github.com/valinet/nbt-aacp/discussions/164#discussioncomment-20662686) |
| F25 | HN-003.255.080 | ✅ CarPlay | music on Legacy (F6) | [bforecast, discussion 166](https://github.com/valinet/nbt-aacp/discussions/166) |
| F25 | L15325B | ✅ Android Auto |  | [miroskey, discussion 200](https://github.com/valinet/nbt-aacp/discussions/200) |
| F25 | M15392A | ✅ CarPlay + Android Auto |  | [GeorJon4, discussion 122](https://github.com/valinet/nbt-aacp/discussions/122) |
| F25 | M15392A | ✅ CarPlay |  | [mmsa-tech, discussion 67](https://github.com/valinet/nbt-aacp/discussions/67) |
| F26 | K15072A | ✅ Android Auto | controller tilt left / right not seen | [mihaianon00, JayJay #274](https://github.com/JayJay3071/nbt-android-auto/issues/274) |
| F26 | L15325B | ✅ Android Auto |  | [naydenov1122-cmd, JayJay #226](https://github.com/JayJay3071/nbt-android-auto/issues/226) |
| F26 | M15392A | 🟡 CarPlay | Australian car: picture only in Park | [luvaofcarz, discussion 15](https://github.com/valinet/nbt-aacp/discussions/15#discussioncomment-20499224) |
| F30 328i | ALB1166 (Alpine) | ✅ CarPlay |  | [Madq92, discussion 218](https://github.com/valinet/nbt-aacp/discussions/218) |
| F30 328i | B13185A | ✅ CarPlay | music on Legacy (F6); wireless | [znaximus, discussion 156](https://github.com/valinet/nbt-aacp/discussions/156) |
| F30 335d | B13322A | 🟡 CarPlay | no music on the default setting | [joshparker0, discussion 228](https://github.com/valinet/nbt-aacp/discussions/228) |
| F30 328i | B13322A | ✅ CarPlay | music on Legacy (F6) | [lukkrudog, discussion 45](https://github.com/valinet/nbt-aacp/discussions/45) |
| F30 318d | H14174A | ✅ CarPlay |  | [kitiviti, discussion 159](https://github.com/valinet/nbt-aacp/discussions/159) |
| F30 320d | I14275A | ✅ CarPlay + Android Auto |  | [dangamd, discussion 46](https://github.com/valinet/nbt-aacp/discussions/46) |
| F30 320i | I14375A | ✅ CarPlay + Android Auto |  | [Im2rnado, discussion 197](https://github.com/valinet/nbt-aacp/discussions/197) |
| F30 | L14472A | ✅ connects |  | [Qnos299, JayJay #34](https://github.com/JayJay3071/nbt-android-auto/issues/34) |
| F30 ActiveHybrid 3 | L15181A | ✅ CarPlay | wireless | [GhostyUte, discussion 241](https://github.com/valinet/nbt-aacp/discussions/241) |
| F30 | – | ✅ connects |  | [BMWF30CXX, JayJay #14](https://github.com/JayJay3071/nbt-android-auto/issues/14#issuecomment-7227314085) |
| F30 | – | ✅ connects |  | [Nunovaz9117, JayJay #113](https://github.com/JayJay3071/nbt-android-auto/issues/113) |
| F30 320d | – | ✅ CarPlay, 🟡 Android Auto |  | [Snaggly, discussion 14](https://github.com/valinet/nbt-aacp/discussions/14) |
| F31 | B13185A | ✅ connects | music on Legacy (F6) | [29rsvkxvtr-eng, JayJay #134](https://github.com/JayJay3071/nbt-android-auto/issues/134) |
| F31 | B13185A | ✅ CarPlay | music on Legacy (F6); cable and wireless | [logisk, discussion 164](https://github.com/valinet/nbt-aacp/discussions/164) |
| F31 | C12341I | 🟡 CarPlay | no music; controller only after a change by hand | [Aleksandar30, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203) |
| F31 320d | C12341I | 🟡 CarPlay | no music; controller only after a change by hand | [Djanlu90, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203) |
| F31 318d | C12341I | 🟡 CarPlay | controller only after a change by hand | [riccardobaccarani, discussion 252](https://github.com/valinet/nbt-aacp/discussions/252) |
| F31 318d | C12341I | 🟡 CarPlay | no music | [roybreaker, JayJay #203](https://github.com/JayJay3071/nbt-android-auto/issues/203) |
| F31 330d | I14275A | ✅ CarPlay |  | [kubas1447-lgtm, discussion 150](https://github.com/valinet/nbt-aacp/discussions/150) |
| F31 335d | I14375A | ✅ Android Auto |  | [CyberWingnut, discussion 208](https://github.com/valinet/nbt-aacp/discussions/208) |
| F31 320d | L15184A | ✅ CarPlay + Android Auto |  | [Ainertas, discussion 255](https://github.com/valinet/nbt-aacp/discussions/255) |
| F31 | L15184A | ✅ connects |  | [davkav, JayJay #131](https://github.com/JayJay3071/nbt-android-auto/issues/131) |
| F31 320d | L15184A | ✅ CarPlay + Android Auto |  | [djjc5wkztb-hash, discussion 126](https://github.com/valinet/nbt-aacp/discussions/126) |
| F31 | – | ✅ connects |  | [aurimelisltu, discussion 16](https://github.com/valinet/nbt-aacp/discussions/16) |
| F31 | – | ✅ connects |  | [radoslaw-gasior1, JayJay #41](https://github.com/JayJay3071/nbt-android-auto/issues/41) |
| F31 | – | ✅ connects |  | [Tdtype, JayJay #67](https://github.com/JayJay3071/nbt-android-auto/issues/67) |
| F32 435i xDrive | B13185A | ✅ CarPlay | music on Legacy (F6) | [alexander-avlichev, discussion 45](https://github.com/valinet/nbt-aacp/discussions/45#discussioncomment-20630593) |
| F32 | G14024I | ✅ connects |  | [clausssik, JayJay #111](https://github.com/JayJay3071/nbt-android-auto/issues/111) |
| F32 435i | G14024I | ✅ CarPlay |  | [Dess1e, discussion 240](https://github.com/valinet/nbt-aacp/discussions/240) |
| F32 435i | H14174A | ✅ CarPlay + Android Auto |  | [Mbowes2, discussion 253](https://github.com/valinet/nbt-aacp/discussions/253) |
| F32 | I14472A | ✅ connects |  | [ranmal07, JayJay #99](https://github.com/JayJay3071/nbt-android-auto/issues/99) |
| F33 420d | L15184A | ✅ CarPlay + Android Auto |  | [BunyaminArslanPXL, discussion 265](https://github.com/valinet/nbt-aacp/discussions/265) |
| F34 330d | G14024I | ✅ Android Auto |  | [BainHAMMER, discussion 68](https://github.com/valinet/nbt-aacp/discussions/68) |
| F34 | – | ✅ CarPlay + Android Auto |  | [nickgzz, JayJay #51](https://github.com/JayJay3071/nbt-android-auto/issues/51#issuecomment-7598004769) |
| F35 | G14024I | ✅ connects |  | [xchf6666-hub, JayJay #56](https://github.com/JayJay3071/nbt-android-auto/issues/56) |
| F35 | – | ✅ connects |  | [CometDream0612, JayJay #43](https://github.com/JayJay3071/nbt-android-auto/issues/43) |
| F36 428i | L15184A | 🟡 connects | Australian car: picture only in Park | [lxfhfut, discussion 15](https://github.com/valinet/nbt-aacp/discussions/15) |
| F36 | – | ✅ connects |  | [kakarotblue, JayJay #42](https://github.com/JayJay3071/nbt-android-auto/issues/42#issuecomment-7312663661) |
| F45 218i | N135675 (Alpine) | ✅ Android Auto |  | [LowriderGTS, discussion 219](https://github.com/valinet/nbt-aacp/discussions/219) |
| F56 Cooper | I14472A | ✅ Android Auto |  | [kaiserdj, discussion 258](https://github.com/valinet/nbt-aacp/discussions/258) |
| F56 JCW | L15184A | ✅ CarPlay + Android Auto |  | [hanupwerkes-dev, discussion 277](https://github.com/valinet/nbt-aacp/discussions/277) |
| F80 M3 | L15184A | 🟡 CarPlay | Australian car: picture only in Park | [mwgaming27, discussion 60](https://github.com/valinet/nbt-aacp/discussions/60) |
| F80 M3 | – | ✅ CarPlay + Android Auto |  | [gotalittlesoul, JayJay #97](https://github.com/JayJay3071/nbt-android-auto/issues/97) |
| F82 | L15184A | ✅ Android Auto |  | [Deadlesszombie, discussion 70](https://github.com/valinet/nbt-aacp/discussions/70) |
| F85 X5 M | L15325B | ✅ CarPlay |  | [danBahnareanu, JayJay #216](https://github.com/JayJay3071/nbt-android-auto/issues/216) |
| I01 i3 | O16255A | ✅ CarPlay |  | [cosminradu01, discussion 274](https://github.com/valinet/nbt-aacp/discussions/274) |
| I01 i3 | O16255A | ✅ CarPlay |  | [welcomec, discussion 15](https://github.com/valinet/nbt-aacp/discussions/15#discussioncomment-20651792) |
