# Changelog

## [0.2.0](https://github.com/JowiAoun/climat/compare/v0.1.0...v0.2.0) (2026-12-24)


### Features

* **app:** show every unit choice on its row ([561fdc4](https://github.com/JowiAoun/climat/commit/561fdc43bddc2ba715b69ea3071769920391bf69))
* **app:** work every control from the keyboard and show empty states ([a806cbf](https://github.com/JowiAoun/climat/commit/a806cbfd9d4d1175fd94880d160fcbf2131a5d9d))
* **charts:** show the chosen metric in the hourly list ([5246683](https://github.com/JowiAoun/climat/commit/5246683e31b1234da38923a407806dcf5c773bbd))
* **gnome:** put the extension on the release page ([cbce31c](https://github.com/JowiAoun/climat/commit/cbce31ccbeb49f6b97a7f859cbb2060ea31f4aa1))
* **gnome:** support GNOME 49, 50 and 51 ([8e3d090](https://github.com/JowiAoun/climat/commit/8e3d090dcc3fd9c45ba0832f4f711f15ebdb461f))
* **libclimat:** average three models for a Canadian forecast ([6a4239b](https://github.com/JowiAoun/climat/commit/6a4239b9df868839e8820f35d9aab62fc7beb82e))
* **mcp:** add an mcp server for ai assistants ([0925e32](https://github.com/JowiAoun/climat/commit/0925e32eafe2ccf3260a270e37c3663de8efb079))


### Fixes

* **alerts:** ask for warnings in the us territories ([41f667b](https://github.com/JowiAoun/climat/commit/41f667bbb66d98a74ae52c81f39872196ade88dc))
* **alerts:** credit ECCC under the licence its data servers use ([c3ad622](https://github.com/JowiAoun/climat/commit/c3ad622bddf09f0a6b9f09fd51d2dfe7a5d6f684))
* **alerts:** keep an nws alert's link only when it is a web page ([69f333e](https://github.com/JowiAoun/climat/commit/69f333ee9588321dc14fd215f7618bcf39fd9806))
* **alerts:** redraw the warning marks and tint the alert tile ([58472dd](https://github.com/JowiAoun/climat/commit/58472ddd8303f312607cfc326afc2a5daeeee322))
* **alerts:** show a canadian warning before its weather starts ([a9b8106](https://github.com/JowiAoun/climat/commit/a9b8106157db234ddedfb232f46eb3c6a83219b4))
* **android:** ignore the command line an intent hands the app ([a805586](https://github.com/JowiAoun/climat/commit/a8055861d64827a3f490d9ca22f218e6cc78efbd))
* **android:** keep pages clear of the status bar and gesture strip ([4d0367f](https://github.com/JowiAoun/climat/commit/4d0367f7d59a147895e2bc165c3bab33d38f7cd5))
* **android:** keep the saved places out of the cloud backup ([44866cb](https://github.com/JowiAoun/climat/commit/44866cb25766a0f7a2d51b42e888fac096af01f9))
* **android:** make use my location work on a phone ([5c11b89](https://github.com/JowiAoun/climat/commit/5c11b894055d4c9f289e46c1a4c95a98661b505c))
* **android:** mark location hardware optional so play lists the app ([cc2538e](https://github.com/JowiAoun/climat/commit/cc2538e9e7ce057277be6ccbe035f792dbd5078d))
* **app:** announce a warning when the window is behind another ([4b227a0](https://github.com/JowiAoun/climat/commit/4b227a0aca141d65520d3945f77122ddef43cfcb))
* **app:** ask for a place on the first launch ([b6bf642](https://github.com/JowiAoun/climat/commit/b6bf642c62df177016c5cddd4090bdc664a5bab4))
* **app:** count the rain axis in round steps and read a chart by touch ([bff18b8](https://github.com/JowiAoun/climat/commit/bff18b8efc018d70b67ba5aa9e7aa16534c73f94))
* **app:** draw place names and alert titles as plain text ([b95dff5](https://github.com/JowiAoun/climat/commit/b95dff5e556359657214892c0453a639edab57fa))
* **app:** keep the qml engines off the network ([4d850f1](https://github.com/JowiAoun/climat/commit/4d850f1aa5c81fc56d98290a63c625b6f6c82c4a))
* **app:** lay the monthly tab out by weekday ([b35b13d](https://github.com/JowiAoun/climat/commit/b35b13d51f251976114e54cf020f6bf155a75be6))
* **app:** point the ECCC licence links at the page that exists ([2ba32b7](https://github.com/JowiAoun/climat/commit/2ba32b7bb4c048b83a82e378d71e4828e0c40990))
* **app:** print the version without a display ([f3102a7](https://github.com/JowiAoun/climat/commit/f3102a76c9cbef238743445279052ad905efb4ef))
* **app:** say each thing once in the picker and the settings ([9c6e156](https://github.com/JowiAoun/climat/commit/9c6e1563adce8278ea0b389896d9814ab8315a68))
* **app:** take the maps tab out until there is a map ([abad0e5](https://github.com/JowiAoun/climat/commit/abad0e5bc78300ad31f12d59e86511656e13830e))
* call freezing rain freezing rain ([37d5678](https://github.com/JowiAoun/climat/commit/37d567829e3a8138cf4d6cb9adae1892f0b6f40f))
* **chart:** keep a winter temperature curve on the chart ([a995fc0](https://github.com/JowiAoun/climat/commit/a995fc0a4bba13394f0fa0848862fc74671707ce))
* **charts:** change the unit on a chart that is already open ([4fd8813](https://github.com/JowiAoun/climat/commit/4fd8813264f77abe6e18f0249e386df4ad112d0e))
* **charts:** keep the line whole and even on a real screen ([663f41d](https://github.com/JowiAoun/climat/commit/663f41dbb6602f19fb9bbe6709471be0c3ebacf8))
* **chart:** stop converting the hourly series twice ([8d26a92](https://github.com/JowiAoun/climat/commit/8d26a926ca933ee17989d6bb72e798d1c6b15876))
* **ci:** name the appimage with the version like every other artefact ([f278988](https://github.com/JowiAoun/climat/commit/f27898855fcb9df7ef8d4d333bdec95bf0128c47))
* **cli:** say a phone gets four tabs ([91b0f69](https://github.com/JowiAoun/climat/commit/91b0f69a6cd211a289c47e7f1c2e7433a20d652f))
* **cli:** say when the warnings could not all be checked ([751b377](https://github.com/JowiAoun/climat/commit/751b377e4d038bfea01cc1b5ed5e0e936d45a204))
* **daemon:** leave when the session bus does ([27e620b](https://github.com/JowiAoun/climat/commit/27e620bffa5aeb9c8141c131feabe0564e60fa34))
* **daemon:** quit when replaced, forget gone clients and wake with the machine ([bc2a5d9](https://github.com/JowiAoun/climat/commit/bc2a5d9705b318b6b7f9854eed907b47f7384d4d))
* **glyphs:** draw a crescent moon and a true raindrop ([cf00250](https://github.com/JowiAoun/climat/commit/cf00250794bd97e09db0c17ccdaf354ed81c62aa))
* **gnome:** name the tiles in the settings window ([52a5f62](https://github.com/JowiAoun/climat/commit/52a5f624d4790a2b7884d44fc0a76b78ecdb0cc9))
* **gnome:** show a reading at once and keep tiles under the windows ([8ab31ed](https://github.com/JowiAoun/climat/commit/8ab31ed86fc0fb7985e5dc5379030a548efe2e7f))
* **gnome:** take the tiles down with their process ([3f80aa5](https://github.com/JowiAoun/climat/commit/3f80aa5c13391636e8db7d31f51ada85d739ca24))
* make the detail cards say what the weather is doing ([4d942c0](https://github.com/JowiAoun/climat/commit/4d942c0768f667681f588b9a7844827a33ca786b))
* **mcp:** leave time in a call to fall back ([69cc3c0](https://github.com/JowiAoun/climat/commit/69cc3c0748aec83f53702ade93272f704cdfb09c))
* name a day for what falls most in it ([b61b09c](https://github.com/JowiAoun/climat/commit/b61b09c6e11ec471da568904e3f49720bc1c166d))
* **net:** answer every caller waiting on the same request ([d031e0e](https://github.com/JowiAoun/climat/commit/d031e0e753cf5f64deef96fb507cdbc095805853))
* **net:** send a conditional request only with a body to fall back on ([afa20f7](https://github.com/JowiAoun/climat/commit/afa20f76063a799fbf4cd5c7933b22728714caf8))
* never read a missing time zone as this machine's ([c5fa2ca](https://github.com/JowiAoun/climat/commit/c5fa2ca11b878bc92f9db7b89d87f8d5aec37b8a))
* **packaging:** make the .deb pull in what it loads by name ([956ab6a](https://github.com/JowiAoun/climat/commit/956ab6ab4f424a228895e06c9af75b7de181b006))
* **packaging:** put the QML modules in the AppImage ([91e19d4](https://github.com/JowiAoun/climat/commit/91e19d43405fc2ad7ea6ecbdabbb0e3eb7a01231))
* **packaging:** ship the Visual C++ runtime with the Windows builds ([bc1f1f2](https://github.com/JowiAoun/climat/commit/bc1f1f21af27789f611636d4c507ec1007273bda))
* **ui:** smooth text in grey and darken the chart's time labels ([956d609](https://github.com/JowiAoun/climat/commit/956d609c99b295eda3a3a5cb591aa32c422f2156))
* **widgets:** keep every reading on the tile clear and current ([154ced6](https://github.com/JowiAoun/climat/commit/154ced6a62d39225296ae0fa2ba8974a8e2d579c))
* **widgets:** line the tiles up in their columns and rows ([b3af6ea](https://github.com/JowiAoun/climat/commit/b3af6ea3904f47bce5dac9111dd21ec8282c9b58))
* **widgets:** never cut the age off a tile's header ([2fe2b76](https://github.com/JowiAoun/climat/commit/2fe2b76585e1d385848b9952f7362d423abb4b47))
* **widgets:** print the list and the version without a display ([afbdd12](https://github.com/JowiAoun/climat/commit/afbdd12bf287992ded606acbaf06e71fc1b15aab))
* **wire:** send the widgets the place's day and the hour it is in ([555c373](https://github.com/JowiAoun/climat/commit/555c3739e2a84afbb13f3bd8d136987aa1e0c895))


### Performance

* **units:** redraw once when a unit system is picked ([6117eca](https://github.com/JowiAoun/climat/commit/6117ecab5ca5e897a588074aafc7419e3117d144))


### Documentation

* **android:** declare approximate location in the data safety answers ([12fca0c](https://github.com/JowiAoun/climat/commit/12fca0c5650489fab3fd0041575ca92b80ba0768))
* bring the release steps, the gaps and the counts up to date ([502c753](https://github.com/JowiAoun/climat/commit/502c753ee29643c954b9e3a6b625ff5395fe2e2f))
* **gnome:** say what was measured, and how to publish ([13ff714](https://github.com/JowiAoun/climat/commit/13ff7144688d53d7b5bddde7fe8e1b0434446ec9))
* **images:** draw the public pictures as a screen does ([a43489d](https://github.com/JowiAoun/climat/commit/a43489d9c0f3606d8c44a64f0ef3d11da924f11b))
* **mcp:** add the licence header ([6493919](https://github.com/JowiAoun/climat/commit/6493919c22a1f1a9d2b07f09189685b34604f845))
* move the LGPL text beside the source offer ([b82ea4a](https://github.com/JowiAoun/climat/commit/b82ea4a3b32176aef03fc49b7109e5f21126656f))
* **readme:** check the release ref and workflow in the attestation command ([9d6cbfa](https://github.com/JowiAoun/climat/commit/9d6cbfa416b878a390bba34c72c14c9f176f1361))
* record that 0.1.0 is out and point at it ([9493688](https://github.com/JowiAoun/climat/commit/94936881e46f33f9e5f8e283b6aee9d419463d8d))
* say what starting the packages found ([b74670f](https://github.com/JowiAoun/climat/commit/b74670ffd621c7df5905e384202aaf96567e03ec))
* stop describing the maps tab ([b76234f](https://github.com/JowiAoun/climat/commit/b76234f36a1cc10ebcc2e6928871becaca3af06e))

## 0.1.0 (2026-09-30)


### Features

* **app:** add an About group with the version, licences and links ([892f541](https://github.com/JowiAoun/climat/commit/892f541ed23ab501c9da2723be41ce1efcd824a7))
* **app:** carry the calendar on into the next month ([32c13e4](https://github.com/JowiAoun/climat/commit/32c13e485dc9878dd3e3bb3cb2268983a1e4ad3a))
* **app:** show both licences in the app, and carry them in every package ([0fbd647](https://github.com/JowiAoun/climat/commit/0fbd647464d5faab4bcdeab21c56c5e39cb9b8ce))


### Fixes

* **alerts:** read a warning's end time in the place's zone ([d5be0e9](https://github.com/JowiAoun/climat/commit/d5be0e9b6bcf29e12fd2064462d133c374d500c0))
* **app:** credit the data sources on the desktop too ([16f6ab1](https://github.com/JowiAoun/climat/commit/16f6ab13f95dd918752db62b7d3f51ada0f4d050))
* **app:** end a sentence that closes on a time with one full stop ([c989270](https://github.com/JowiAoun/climat/commit/c9892707cde2a0bdd2d336fa0b1a07359ca03747))
* **app:** keep a reading or a time on one line in card text ([8707267](https://github.com/JowiAoun/climat/commit/8707267311bdcfd44b1d0b9d550d0e97cd1ccfd2))
* **app:** keep the night sky from drawing on the text ([0bfd073](https://github.com/JowiAoun/climat/commit/0bfd07307baf37601c6955a957817e31826571db))
* **app:** let the detail cards share the row ([740bce7](https://github.com/JowiAoun/climat/commit/740bce7cc5bfba5f8a119d3d8f395d4e8badb435))
* **app:** say noon and midnight in a sentence ([aea6375](https://github.com/JowiAoun/climat/commit/aea63757226bf7d79a8c3dacf90d96bed48e13a5))
* **app:** say the forecast is coming on a first run ([af71ce0](https://github.com/JowiAoun/climat/commit/af71ce04940e96e94eaf6e94ba6499e8d0770edc))
* **app:** say why a refresh failed in words a reader can use ([e631c0d](https://github.com/JowiAoun/climat/commit/e631c0d35b19a895ca309d4a69206f14451d9cbf))
* **app:** show no air quality as a dash, not as a good reading ([684eba2](https://github.com/JowiAoun/climat/commit/684eba24e57dc59549edfa5cf26877780cd85948))
* **app:** show the gust as a figure, like the speed above it ([767ad4d](https://github.com/JowiAoun/climat/commit/767ad4da56f95e626667a110eb586535071be9ae))
* **app:** show the whole condition in the phone's headline ([55a1e44](https://github.com/JowiAoun/climat/commit/55a1e4442f134f1a7ac770544acd8327d993e68f))
* **app:** spell a length of day the way the desktop tile does ([29b2d9a](https://github.com/JowiAoun/climat/commit/29b2d9ace18acd07f657111fd3b6ef020fe126aa))
* **app:** tell the reader what the empty maps tab means ([b64295e](https://github.com/JowiAoun/climat/commit/b64295e9416a1445ea812a114ec58918ff8833e2))
* **app:** write the last title-case labels in sentence case ([93914b0](https://github.com/JowiAoun/climat/commit/93914b0d3ab5012e220e102ccd8bd47d42dce0a3))
* **app:** write translucent screenshots the same on every cpu ([42c872a](https://github.com/JowiAoun/climat/commit/42c872a179b5b8f816549d1c3fec377ddba8b915))
* **ci:** build the msi from the staged files, and fail on a warning ([e740e37](https://github.com/JowiAoun/climat/commit/e740e37e09d4f8daa2c9ba7db94c452322656c3c))
* **ci:** get the deb, flatpak, windows and appimage jobs to package ([a0bc125](https://github.com/JowiAoun/climat/commit/a0bc1253c3c7b1f4c4625229c31f4d9053bec9e0))
* **ci:** pin wix 5 and leave the nmea plugin out of the appimage ([2705b31](https://github.com/JowiAoun/climat/commit/2705b3180c9793f13e91dbeff52a3302c89a9c64))
* **ci:** start the release build from the tag release-please makes ([eb22d33](https://github.com/JowiAoun/climat/commit/eb22d333733bd110473bd8634736bef5d8bb9f4e))
* **cli:** name the day a warning ends, and print a repeated one once ([65bc5c1](https://github.com/JowiAoun/climat/commit/65bc5c12f09d780498764853309a1562917752d6))
* **libclimat:** hand out a temporary result's value by value ([28adad8](https://github.com/JowiAoun/climat/commit/28adad81a2dd64205bb0faa1d575295e0f8dc711))
* **libclimat:** spell Open-Meteo's licence the way the other sources do ([2bfddea](https://github.com/JowiAoun/climat/commit/2bfddea95923642111f71d998fbd316215a0e2f6))
* **packaging:** take the double hyphens out of the installer's comment ([aa04d7e](https://github.com/JowiAoun/climat/commit/aa04d7ea5e9e05b0f461bbdcec7126eafa0446da))
* **tests:** end the unit separator escape where it was meant to end ([b14b5e9](https://github.com/JowiAoun/climat/commit/b14b5e963b1d7834b04bc2036fca8ab36e713010))


### Documentation

* count the strings the catalogue holds today ([ed00b66](https://github.com/JowiAoun/climat/commit/ed00b665eaab58f95db8728c86b3f1c772c9be3a))
* point at the nws alerts page that still exists ([6a25e4d](https://github.com/JowiAoun/climat/commit/6a25e4d28d77a8050bd5d4477f510f1456cda9cd))
* record the pages settings and date the 0.1.0 note ([55c3d36](https://github.com/JowiAoun/climat/commit/55c3d363860469037848f4315107319348368a32))
* record what stood between the repository and a first release ([494a522](https://github.com/JowiAoun/climat/commit/494a522e4634004db0ee0d1d421f218dfb9aa7e1))
* say what the release rehearsals proved and what is still open ([8d7e2a4](https://github.com/JowiAoun/climat/commit/8d7e2a4c3884f26b035fc2f3c0e2933261cebe5e))
* say where the credits are and what Android does today ([f2e2394](https://github.com/JowiAoun/climat/commit/f2e23940391fae56548ef228eeb0475252e389be))
