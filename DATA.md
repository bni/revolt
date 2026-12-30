# Syndicate original game files
Revolt needs the original Syndicate game data files. You have to supply them yourself from [GOG](https://www.gog.com/en/game/syndicate)  or the original media.

## Where to put the game data files
* **macOS**: `~/Library/Application Support/Syndicate/`
* **Windows**: Revolt should find a GOG install automatically.

If Revolt fails to find files automatically you will get a dialog to locate them.

## Versions
Syndicate Plus and Syndicate: American Revolt game files are what you have when buying this game on GOG.

The floppy version is rare and the way to have it is the original big box release from 1993.

### Syndicate (floppy)
The files are inside the `DATA` subdirectory.

### Syndicate Plus
The files are inside the `SYNDICAT/DATA` subdirectory.

### Syndicate: American Revolt
The files are inside the `DATADISK/DATA` subdirectory.

## _Developer_ data files and bundling the original data

Put each data set in the repository root and select the one to bundle with `FS_ORIGINAL_DATA`:

```bash
cmake -DFS_ORIGINAL_DATA=data_plus -B build
```

```
data_floppy/    # Syndicate original release floppy version
data_plus/      # Syndicate Plus version (SYNDICAT folder)
data_revolt/    # Syndicate: American Revolt (DATADISK folder)
```

By default the original Syndicate data is **not** deployed with the application.

To bundle the selected data set with the application — copying it into the macOS
app bundle (`Contents/Resources`) or next to the executable on Windows/Linux
(`<exe-dir>/data`) — enable `FS_DEPLOY_ORIGINAL_DATA`:

```bash
cmake -DFS_DEPLOY_ORIGINAL_DATA=ON -B build
```

## Required files and their checksums

CRC32 is checked every time the game starts.

| File | Syndicate (floppy) | Syndicate Plus | Syndicate: American Revolt |
| --- | --- | --- | --- |
| `col01.dat` | d5b20832 | d5b20832 | d5b20832 |
| `game01.dat` | 1744a4bb | 1744a4bb | 1744a4bb |
| `game02.dat` | 5d2131fe | 5d2131fe | 5d2131fe |
| `game03.dat` | 50bf72fb | 50bf72fb | 50bf72fb |
| `game04.dat` | 538da04f | 538da04f | 538da04f |
| `game05.dat` | f27498f8 | f27498f8 | 0cc1d1b6 |
| `game06.dat` | 7d650182 | 7d650182 | 7d650182 |
| `game07.dat` | afda7a3c | afda7a3c | afda7a3c |
| `game08.dat` | 7c2a9588 | 7c2a9588 | 4adfe1fa |
| `game09.dat` | 72c89c7b | 72c89c7b | 72c89c7b |
| `game10.dat` | 9e5726a4 | 9e5726a4 | 9e5726a4 |
| `game11.dat` | 79130ff6 | 79130ff6 | 79130ff6 |
| `game12.dat` | a430560a | a430560a | a430560a |
| `game13.dat` | fdab1315 | fdab1315 | fdab1315 |
| `game14.dat` | da4d8ab5 | da4d8ab5 | 96a1db28 |
| `game15.dat` | f64905a7 | f64905a7 | f64905a7 |
| `game16.dat` | e2720169 | e2720169 | 4139d850 |
| `game17.dat` | 038a2b4f | 038a2b4f | 9a74f5ae |
| `game18.dat` | a6c4ee1f | a6c4ee1f | a6c4ee1f |
| `game19.dat` | c588c97d | c588c97d | c588c97d |
| `game20.dat` | ff62cb6c | ff62cb6c | ff62cb6c |
| `game21.dat` | 148646e8 | 148646e8 | e904df80 |
| `game22.dat` | 626a2a09 | 626a2a09 | 626a2a09 |
| `game23.dat` | 4933e6aa | 4933e6aa | 0a1e147d |
| `game24.dat` | bb11b334 | bb11b334 | 941a9ad2 |
| `game25.dat` | 8212096c | 8212096c | 8212096c |
| `game26.dat` | 262554ea | 262554ea | 09513fbd |
| `game27.dat` | 9ef8629e | 9ef8629e | 9ef8629e |
| `game28.dat` | 27b8c6bd | 27b8c6bd | 27b8c6bd |
| `game29.dat` | c934fcb3 | c934fcb3 | 42fd9cf3 |
| `game30.dat` | e5eb9c54 | e5eb9c54 | f22a2123 |
| `game31.dat` | fe0288f6 | fe0288f6 | fe0288f6 |
| `game32.dat` | 0f6093eb | 0f6093eb | 19f26fe1 |
| `game33.dat` | ab79ef1e | ab79ef1e | ab79ef1e |
| `game34.dat` | ecfd5059 | ecfd5059 | 0b4e426b |
| `game35.dat` | 1ec7dbab | 1ec7dbab | 1ec7dbab |
| `game36.dat` | ea0615a8 | ea0615a8 | eb209b3d |
| `game37.dat` | 900f09d5 | 900f09d5 | 3ca4d7ca |
| `game38.dat` | ef3a503c | ef3a503c | ef3a503c |
| `game39.dat` | 2cbc56f0 | 2cbc56f0 | 2d21cce1 |
| `game40.dat` | 3c542982 | 3c542982 | 3c542982 |
| `game41.dat` | 74004285 | 74004285 | 74004285 |
| `game42.dat` | 68ba0b77 | 68ba0b77 | 7c7721e0 |
| `game43.dat` | 4d8bfc18 | 4d8bfc18 | 4d8bfc18 |
| `game44.dat` | b28d9afa | b28d9afa | a1aacb84 |
| `game45.dat` | 2b587b9a | 2b587b9a | 2b587b9a |
| `game46.dat` | a0ede3f1 | a0ede3f1 | b9813ceb |
| `game47.dat` | 53a2a47b | 53a2a47b | 965bbf22 |
| `game48.dat` | 3d1a0d3d | 3d1a0d3d | 3d1a0d3d |
| `game49.dat` | 4af9012c | 4af9012c | 9b7b1dcd |
| `game50.dat` | 9c452388 | 9c452388 | 9c452388 |
| `game90.dat` | ef00fdce | ef00fdce | ef00fdce |
| `game91.dat` | 45b3f1fb | 45b3f1fb | f97d2417 |
| `game92.dat` | 799dbf67 | 799dbf67 | 0e0d553e |
| `game93.dat` | 9e61f0b6 | 9e61f0b6 | 108f799a |
| `game94.dat` | 43379c79 | 43379c79 | 6c156272 |
| `game95.dat` | 27020a8d | 27020a8d | ef622c15 |
| `game96.dat` | 8aed8e9a | 8aed8e9a | d129ef03 |
| `game97.dat` | 615d3852 | 615d3852 | 615d3852 |
| `game98.dat` | 865f738f | 865f738f | 865f738f |
| `game99.dat` | d235ad10 | d235ad10 | d235ad10 |
| `gsound-0.dat` | — | 005004f4 | 005004f4 |
| `gsound-0.tab` | — | 103da8a8 | 103da8a8 |
| `gsound-d.dat` | — | — | 005004f4 |
| `gsound-d.tab` | — | — | 103da8a8 |
| `hblk01.dat` | 8d879d22 | 8d879d22 | 8d879d22 |
| `hele-0.ani` | e4a3b8cf | e4a3b8cf | e4a3b8cf |
| `hfnt01.dat` | 597b03b7 | 597b03b7 | 597b03b7 |
| `hfra-0.ani` | ee1b6d20 | ee1b6d20 | ee1b6d20 |
| `hpal01.dat` | b6fd124e | b6fd124e | b6fd124e |
| `hpal02.dat` | 283bc0bd | 283bc0bd | 283bc0bd |
| `hpal03.dat` | 409b5b88 | 409b5b88 | 409b5b88 |
| `hpal04.dat` | c915a753 | c915a753 | c915a753 |
| `hpal05.dat` | 1e51bb7f | 1e51bb7f | 1e51bb7f |
| `hpalette.dat` | 58078cd1 | 58078cd1 | 58078cd1 |
| `hpointer.dat` | 92761909 | 92761909 | 92761909 |
| `hpointer.tab` | 0ecf607a | 0ecf607a | 0ecf607a |
| `hreq.dat` | 44da2d8e | 44da2d8e | 44da2d8e |
| `hspr-0-d.dat` | — | — | eb19a4a7 |
| `hspr-0-d.tab` | — | — | e84a61c2 |
| `hspr-0.dat` | 133848aa | 133848aa | — |
| `hspr-0.tab` | e84a61c2 | e84a61c2 | — |
| `hspr-1-d.dat` | — | — | 795d025d |
| `hspr-1-d.tab` | — | — | eaa90cfe |
| `hspr-1.dat` | — | 9f59df13 | — |
| `hspr-1.inf` | — | b12db801 | — |
| `hspr-1.tab` | — | eaa90cfe | — |
| `hsta-0.ani` | 1c6a3f00 | 1c6a3f00 | 1c6a3f00 |
| `intro.dat` | 36518235 | 36518235 | 36518235 |
| `intro.xmi` | 40503238 | 40503238 | 40503238 |
| `isnds-0.dat` | 0629190b | 0629190b | 0629190b |
| `isnds-0.tab` | 6aa1f397 | 6aa1f397 | 6aa1f397 |
| `isnds-1.dat` | 56be65c2 | 56be65c2 | 56be65c2 |
| `isnds-1.tab` | 476770a5 | 476770a5 | 476770a5 |
| `map01.dat` | 009b8504 | 009b8504 | 009b8504 |
| `map02.dat` | cc34445a | cc34445a | cc34445a |
| `map03.dat` | dc049652 | dc049652 | dc049652 |
| `map04.dat` | c35c3d54 | c35c3d54 | c35c3d54 |
| `map05.dat` | 1083196c | 1083196c | 1083196c |
| `map06.dat` | 82a4b067 | 82a4b067 | 82a4b067 |
| `map07.dat` | afd79bda | afd79bda | afd79bda |
| `map08.dat` | fc048b2d | fc048b2d | d86001da |
| `map09.dat` | 2b31fca6 | 2b31fca6 | 2b31fca6 |
| `map10.dat` | a88f6d0a | a88f6d0a | a88f6d0a |
| `map11.dat` | 575ec14b | 575ec14b | 575ec14b |
| `map12.dat` | 34cdf314 | 34cdf314 | 34cdf314 |
| `map13.dat` | 7b4af22c | 7b4af22c | 7b4af22c |
| `map15.dat` | 3146bf46 | 3146bf46 | 3146bf46 |
| `map16.dat` | 28f6062e | 28f6062e | 28f6062e |
| `map17.dat` | 114c8ed2 | 114c8ed2 | 114c8ed2 |
| `map18.dat` | df92352c | df92352c | df92352c |
| `map19.dat` | 3bbf2d9a | 3bbf2d9a | 3bbf2d9a |
| `map20.dat` | b5b24fa8 | b5b24fa8 | b5b24fa8 |
| `map21.dat` | e98811c4 | e98811c4 | e98811c4 |
| `map31.dat` | 92a99baa | 92a99baa | 92a99baa |
| `map32.dat` | f2cc652d | f2cc652d | f2cc652d |
| `map34.dat` | 0649e194 | 0649e194 | 0649e194 |
| `map35.dat` | 505de14f | 505de14f | 505de14f |
| `map37.dat` | 2b03bf91 | 2b03bf91 | 2b03bf91 |
| `map38.dat` | 93d75aef | 93d75aef | 93d75aef |
| `map39.dat` | 6345f846 | 6345f846 | 6345f846 |
| `map40.dat` | f6e7a813 | f6e7a813 | f6e7a813 |
| `map41.dat` | 734e5de8 | 734e5de8 | 734e5de8 |
| `map43.dat` | c3a594bc | c3a594bc | c3a594bc |
| `map50.dat` | 37d851e1 | 37d851e1 | 37d851e1 |
| `map51.dat` | 2f6b44ac | 2f6b44ac | 2f6b44ac |
| `map52.dat` | aff2fe8f | aff2fe8f | aff2fe8f |
| `map53.dat` | e9c9dee3 | e9c9dee3 | e9c9dee3 |
| `map54.dat` | 07badd63 | 07badd63 | 07badd63 |
| `map55.dat` | e271e25e | e271e25e | e271e25e |
| `map56.dat` | 2f45b7e0 | 2f45b7e0 | 2f45b7e0 |
| `map57.dat` | 7be6233d | 7be6233d | 7be6233d |
| `map58.dat` | 8b238abc | 8b238abc | 8b238abc |
| `map60.dat` | 4feb9255 | 4feb9255 | 4feb9255 |
| `map61.dat` | 2111612b | 2111612b | 2111612b |
| `map62.dat` | 5fba3f69 | 5fba3f69 | 5fba3f69 |
| `map63.dat` | d2d7294a | d2d7294a | d2d7294a |
| `map64.dat` | ba8982fd | ba8982fd | ba8982fd |
| `map65.dat` | cc6eaba7 | cc6eaba7 | cc6eaba7 |
| `map66.dat` | d09adcab | d09adcab | d09adcab |
| `map67.dat` | d80d5a96 | d80d5a96 | d80d5a96 |
| `map70.dat` | e077e7f1 | e077e7f1 | e077e7f1 |
| `map71.dat` | 66655299 | 66655299 | 66655299 |
| `map72.dat` | f3c00808 | f3c00808 | f3c00808 |
| `map73.dat` | 012470c6 | 012470c6 | 012470c6 |
| `map80.dat` | d72f729c | d72f729c | d72f729c |
| `map81.dat` | 23a7dbeb | 23a7dbeb | 23a7dbeb |
| `map82.dat` | 1e8e2938 | 1e8e2938 | 1e8e2938 |
| `map90.dat` | 52afb2f8 | 52afb2f8 | 52afb2f8 |
| `map91.dat` | c0615425 | c0615425 | c0615425 |
| `map92.dat` | c3040ad9 | c3040ad9 | c3040ad9 |
| `map93.dat` | bdc6244e | bdc6244e | bdc6244e |
| `map94.dat` | 37113d1b | 37113d1b | 37113d1b |
| `mbrief.dat` | c8226234 | c8226234 | c8226234 |
| `mbrieout.dat` | 286d48fd | 286d48fd | 286d48fd |
| `mconfout.dat` | dd70ac7b | dd70ac7b | dd70ac7b |
| `mconfup.dat` | bd80c0cd | bd80c0cd | bd80c0cd |
| `mconscr.dat` | 8daa903a | 8daa903a | 8daa903a |
| `mdebrief.dat` | 2a845cf5 | 2a845cf5 | 2a845cf5 |
| `mdeout.dat` | e7637793 | e7637793 | e7637793 |
| `mendlose.dat` | 28cddfcc | 28cddfcc | 28cddfcc |
| `mendwin.dat` | 1b4cd748 | 1b4cd748 | 1b4cd748 |
| `mfnt-0.dat` | 190cc7b1 | 190cc7b1 | 190cc7b1 |
| `mfnt-0.tab` | 7d50eb7b | 7d50eb7b | 7d50eb7b |
| `mgamewin.dat` | bfbd6633 | bfbd6633 | bfbd6633 |
| `miss01.dat` | bed631b3 | 7fa36723 | 7fa36723 |
| `miss02.dat` | eae1d9be | 909cd6b6 | 909cd6b6 |
| `miss03.dat` | 46213ca1 | ecd488bd | ecd488bd |
| `miss04.dat` | 280d2609 | 8b18ebda | 8b18ebda |
| `miss05.dat` | 11e9c950 | bc8d9073 | d15be15e |
| `miss06.dat` | 1894b49c | 93a6664d | 93a6664d |
| `miss07.dat` | d9a74a4d | 66aa74a6 | 66aa74a6 |
| `miss08.dat` | f15c4995 | d99beb47 | 64fca39f |
| `miss09.dat` | 0ac594b9 | b9ca8387 | b9ca8387 |
| `miss10.dat` | bcb9557b | d4419690 | d4419690 |
| `miss11.dat` | d96014c6 | 97286143 | 97286143 |
| `miss12.dat` | b47b3bab | 4e5f7521 | 4e5f7521 |
| `miss13.dat` | 35bb7a3d | e10584c8 | e10584c8 |
| `miss14.dat` | aea3254a | 5c4cae61 | 3c585fcf |
| `miss15.dat` | b102159b | 8047f1c5 | 8047f1c5 |
| `miss16.dat` | 5a9ce37c | 4e810a18 | f015e4a1 |
| `miss17.dat` | 6a7bcedb | 6ea8a45b | 8132b1be |
| `miss18.dat` | 947a4a3c | 64f4ff73 | 64f4ff73 |
| `miss19.dat` | 64476d49 | a6c039db | a6c039db |
| `miss20.dat` | c7979c68 | a5eb9006 | a5eb9006 |
| `miss21.dat` | bd508f50 | 8601e49c | cfca04d2 |
| `miss22.dat` | d153417d | d9f18e61 | d9f18e61 |
| `miss23.dat` | 8667547f | a8081be2 | 5d9885f8 |
| `miss24.dat` | 24cb3416 | 75bf0983 | 23c2bd4b |
| `miss25.dat` | 463f7116 | 1530ccfb | 1530ccfb |
| `miss26.dat` | 4e692df4 | 39642092 | 3621b25e |
| `miss27.dat` | cee042ac | 5b28d5d6 | 5b28d5d6 |
| `miss28.dat` | db20d85e | 50196546 | 50196546 |
| `miss29.dat` | 562bc3a1 | ba4bc443 | c8937829 |
| `miss30.dat` | c167b231 | fd8d6848 | 5e1e2311 |
| `miss31.dat` | a8aab131 | 34ef0868 | 34ef0868 |
| `miss32.dat` | c9de0185 | 4a91dd75 | a1a63cb7 |
| `miss33.dat` | 93b19d78 | 1db9241f | 9dfcaf8b |
| `miss34.dat` | 7e1e4d0d | 169d299e | 0fa32f61 |
| `miss35.dat` | dd17784b | 9e8576cd | 9e8576cd |
| `miss36.dat` | 088e7129 | 5120d9bf | 3b4b0459 |
| `miss37.dat` | 89feb53d | 57178ccb | 1253ee00 |
| `miss38.dat` | 21372d4f | 78a27e91 | 78a27e91 |
| `miss39.dat` | 90971735 | 866298d4 | fcede358 |
| `miss40.dat` | 3dc333ce | 0d302cbd | 0d302cbd |
| `miss41.dat` | 197a8fd7 | 99854a5f | 99854a5f |
| `miss42.dat` | 111609ef | 55e490e4 | 4b61620d |
| `miss43.dat` | 82ffaade | 650381b5 | 650381b5 |
| `miss44.dat` | 4208f13f | c46100a9 | 050e69a2 |
| `miss45.dat` | 6595f43e | f4cb3a7e | f4cb3a7e |
| `miss46.dat` | e5651ef4 | e655bd12 | e0a83dc0 |
| `miss47.dat` | a53584ee | 4783a104 | 19c1ac53 |
| `miss48.dat` | a768e6c3 | 89155558 | 89155558 |
| `miss49.dat` | cdb9e1fa | 9a23f3a4 | 0778d3ff |
| `miss50.dat` | aab31c33 | 9b4d95c5 | 9b4d95c5 |
| `miss101.dat` | 322ffcdd | 6eb6f24d | 41f3fa61 |
| `miss102.dat` | ee605f74 | 38aae45d | 38aae45d |
| `miss103.dat` | b379296d | 333b39cc | 333b39cc |
| `miss104.dat` | 05f6eb7a | ec542db3 | ec542db3 |
| `miss105.dat` | ca79745b | fa698621 | 6d4f0ee0 |
| `miss106.dat` | ddd8e06a | 7b614820 | 7b614820 |
| `miss107.dat` | 1a0be256 | fa1e0ef0 | fa1e0ef0 |
| `miss108.dat` | 159d0362 | c9642c55 | c0725a44 |
| `miss109.dat` | 8344f71d | fad8099f | fad8099f |
| `miss110.dat` | 37753158 | 57742edf | 57742edf |
| `miss111.dat` | eeb5f8db | 90c0c9f5 | 9b0c9370 |
| `miss112.dat` | 6edaf03a | b665dfad | e2d55814 |
| `miss113.dat` | edf62893 | ada63b2c | 159827e6 |
| `miss114.dat` | aee162b0 | 96d76c3d | 5a43b533 |
| `miss115.dat` | 4251c260 | b89e9592 | 78cbbe95 |
| `miss116.dat` | e202c5ab | 489823bc | e6e47722 |
| `miss117.dat` | 96d00e21 | 8f96c343 | d2cb98f2 |
| `miss118.dat` | 32cb4164 | ff6a9279 | ff6a9279 |
| `miss119.dat` | 4a2ffcaf | 7f8c528e | 7f8c528e |
| `miss120.dat` | 6eda3a9d | cccd05ec | cccd05ec |
| `miss121.dat` | f39b93c3 | d7219936 | 753de8f5 |
| `miss122.dat` | 5f430eb2 | a902953f | a902953f |
| `miss123.dat` | 1f39eaff | 8332a6c9 | ad6da453 |
| `miss124.dat` | 5383dd54 | b4438124 | dde98714 |
| `miss125.dat` | 7f94a89d | 6731a2d0 | 81155593 |
| `miss126.dat` | 6f9c4045 | 4b168fa4 | 8a15e25c |
| `miss127.dat` | 49cf48a9 | 16d58b43 | 16d58b43 |
| `miss128.dat` | f117ffb7 | 89764fe8 | 89764fe8 |
| `miss129.dat` | c15ea7e1 | 5f15a2de | b1b673ac |
| `miss130.dat` | db5a032d | ddb48ac4 | 8dddf7e7 |
| `miss131.dat` | 136ae13a | 10045669 | cafe9624 |
| `miss132.dat` | ac1487f9 | 8f7080f0 | 807a7bbe |
| `miss133.dat` | c89403e7 | ad7fd98f | 04d11c89 |
| `miss134.dat` | 692a0d3f | f211e46c | 19cada1d |
| `miss135.dat` | 5213c974 | 997be9ad | 2897f37d |
| `miss136.dat` | ab36c955 | 53d665ed | cd8edc1a |
| `miss137.dat` | c6fe6ef9 | 7fe8b75e | 7c092452 |
| `miss138.dat` | 89d0eddc | 6398f136 | 6398f136 |
| `miss139.dat` | a3678844 | 9c51ef34 | 736d9b3c |
| `miss140.dat` | c014203f | 9835850e | 9835850e |
| `miss141.dat` | 82ea0dec | 7bcb405d | 7bcb405d |
| `miss142.dat` | d314292e | 02c16982 | 5880a051 |
| `miss143.dat` | dbd33308 | c39e0003 | c39e0003 |
| `miss144.dat` | 6ca621ce | 6499c93b | 3769cffa |
| `miss145.dat` | b072903d | 85068985 | 85068985 |
| `miss146.dat` | daf8a240 | a7d13ef9 | 25bc663a |
| `miss147.dat` | b4e61c49 | 40d95b80 | e78da9e1 |
| `miss148.dat` | b8ebdabd | 56652cd6 | 56652cd6 |
| `miss149.dat` | 25d888c9 | 1b43b9a6 | b5aec969 |
| `miss150.dat` | 7becb20c | ad4fe254 | e82b0046 |
| `miss201.dat` | 9019f0cb | 8d8d08bb | 8d8d08bb |
| `miss202.dat` | 62d5ed3d | 82213496 | 82213496 |
| `miss203.dat` | 2124165d | db5f390c | db5f390c |
| `miss204.dat` | 5c7082db | ab93ed85 | ab93ed85 |
| `miss205.dat` | af3f3ac0 | 63d0af15 | 9e898f6a |
| `miss206.dat` | f91b3636 | a74e30d5 | a74e30d5 |
| `miss207.dat` | 8dd7fa38 | c1eb5759 | c1eb5759 |
| `miss208.dat` | 80e16972 | fd50789c | 211eeb26 |
| `miss209.dat` | 602cb14e | 11e79222 | ba582e38 |
| `miss210.dat` | e7f10f97 | 735da8b0 | 735da8b0 |
| `miss211.dat` | d3521d86 | 5993a407 | 5993a407 |
| `miss212.dat` | 3e5193fb | b9a2fb5e | b9a2fb5e |
| `miss213.dat` | 8c255be4 | 1b809dd4 | 84709fc6 |
| `miss214.dat` | c8e4f919 | 8f1baf2a | ac3978ed |
| `miss215.dat` | ffe062f3 | f32c4782 | f32c4782 |
| `miss216.dat` | e120ae46 | 519460b8 | 777b2b31 |
| `miss217.dat` | 29e8420f | 37eb8900 | 6489def9 |
| `miss218.dat` | 47a1dfd7 | 770f546f | 770f546f |
| `miss219.dat` | cf4a3f72 | e650c1d3 | e650c1d3 |
| `miss220.dat` | 06e9f795 | 7f064176 | 7f064176 |
| `miss221.dat` | 3f315059 | 513bc5e0 | c432776c |
| `miss222.dat` | f2bec21a | be8cb7d2 | be8cb7d2 |
| `miss223.dat` | 5d5bd825 | 82356714 | 4a116b06 |
| `miss224.dat` | 65f0d47b | 964c9500 | 2b1ba018 |
| `miss225.dat` | 5544d473 | 236494e4 | 6fb7be43 |
| `miss226.dat` | 78b82433 | aa056474 | 014a64b3 |
| `miss227.dat` | ccb49de7 | f9df2172 | f9df2172 |
| `miss228.dat` | d7d7cb10 | 7f3b5a55 | 7f3b5a55 |
| `miss229.dat` | ffe3f90e | 7526aaa4 | 22185f0e |
| `miss230.dat` | 84f66e71 | 5f0e62ba | abae4243 |
| `miss231.dat` | 5518213f | 03988f91 | 03988f91 |
| `miss232.dat` | 31d1dc53 | 01bef83f | 3ed7c7f9 |
| `miss233.dat` | ca047fb9 | 816ce505 | 816ce505 |
| `miss234.dat` | 3d747260 | 78c08d24 | ff2f82bd |
| `miss235.dat` | dd991073 | 64ecfbcd | 64ecfbcd |
| `miss236.dat` | a86baff3 | 1f0b043b | ada8b080 |
| `miss237.dat` | e737ce6b | 3699e579 | 7f8a719c |
| `miss238.dat` | 72d02b90 | e64d2396 | e64d2396 |
| `miss239.dat` | 5a418418 | 9371de65 | 02a69daa |
| `miss240.dat` | b3cb90f0 | f35be5b0 | f35be5b0 |
| `miss241.dat` | 88edeecf | f4f060f7 | f4f060f7 |
| `miss242.dat` | 200df2bd | 938dd3d3 | d9393f64 |
| `miss243.dat` | 100855a2 | 7695d0da | 7695d0da |
| `miss244.dat` | 145eb0d8 | 6427ac00 | 32579be7 |
| `miss245.dat` | b1fa2b04 | 6b404ba4 | 6b404ba4 |
| `miss246.dat` | b3a190c5 | bf83579e | a9bf20e6 |
| `miss247.dat` | 4cc18c1c | 4f75782e | 6c68024f |
| `miss248.dat` | 9b381c24 | c3799507 | c3799507 |
| `miss249.dat` | 29c8b7ba | 68521f14 | 7fedc747 |
| `miss250.dat` | 15e040a4 | 222a161d | 222a161d |
| `miss301.dat` | 528f0f3e | 7b036739 | 7b036739 |
| `miss302.dat` | 37b36bfc | 47314bd4 | 47314bd4 |
| `miss303.dat` | 4c7869e6 | 5cb5e7d6 | 5cb5e7d6 |
| `miss304.dat` | c702ae42 | f5322f6c | f5322f6c |
| `miss305.dat` | 45d241d9 | 1eada995 | 866d5d58 |
| `miss306.dat` | 4e6b1fb3 | 8d4aebba | 8d4aebba |
| `miss307.dat` | 7cfbaf25 | 6a14c497 | 6a14c497 |
| `miss308.dat` | d1103198 | 1b8a951e | 0989f221 |
| `miss309.dat` | 6602a426 | ef58f023 | ef58f023 |
| `miss310.dat` | a5449b62 | ce9bb29a | ce9bb29a |
| `miss311.dat` | 202b33bd | 4b65f7a0 | 4b65f7a0 |
| `miss312.dat` | 64034c54 | 0969f601 | 0969f601 |
| `miss313.dat` | 70693666 | 1b7510af | 1b7510af |
| `miss314.dat` | d3386c31 | 26aa2535 | 515b735b |
| `miss315.dat` | a01ad06c | cb43870a | cb43870a |
| `miss316.dat` | 291edbc5 | e5aac1f6 | 7f634d45 |
| `miss317.dat` | a6167070 | 3391ebc8 | 3f19d09d |
| `miss318.dat` | 8ef1c002 | 61731616 | 61731616 |
| `miss319.dat` | cf089484 | 7a4eafe8 | 7a4eafe8 |
| `miss320.dat` | de230282 | 008e7a29 | 008e7a29 |
| `miss321.dat` | a17810f2 | ebdd03b9 | a996e5c8 |
| `miss322.dat` | 1018f044 | 44ccfbb7 | 44ccfbb7 |
| `miss323.dat` | 3288e49e | 5408c558 | 056d2550 |
| `miss324.dat` | e833f45e | a2543cc6 | be9bfe57 |
| `miss325.dat` | 5cd14741 | b05ca574 | b05ca574 |
| `miss326.dat` | 500e6811 | 39ae4710 | 7b1323cf |
| `miss327.dat` | 4a349368 | 7d6129fb | 7d6129fb |
| `miss328.dat` | 21e82ae0 | 363fab26 | 363fab26 |
| `miss329.dat` | 8d2f5a17 | 8a91052c | b104397e |
| `miss330.dat` | 446335f3 | 1a2df61a | 7c2199ca |
| `miss331.dat` | f6a87fe5 | 1e84a61a | 1e84a61a |
| `miss332.dat` | 0b395d83 | 1ae62eb5 | 009b8062 |
| `miss333.dat` | c398f747 | 31e36301 | 31e36301 |
| `miss334.dat` | 94720a7d | dd52e9fc | c0ca4a02 |
| `miss335.dat` | 85706da9 | 248492aa | 248492aa |
| `miss336.dat` | 3bbdca5a | 31c6973e | 375c457f |
| `miss337.dat` | f4dce412 | 7d892377 | c788c185 |
| `miss338.dat` | bbbce892 | 7a4910d5 | 7a4910d5 |
| `miss339.dat` | 93b272f1 | ba9b512d | 0a0bc4a2 |
| `miss340.dat` | 7e23bf25 | 78e137b8 | 78e137b8 |
| `miss341.dat` | c4efc885 | d1b0fe78 | d1b0fe78 |
| `miss342.dat` | bfc81079 | ead2554c | f972e049 |
| `miss343.dat` | 74faa1b2 | 2bd16b4b | 2bd16b4b |
| `miss344.dat` | aabc644d | 7cb6e55f | ef43235c |
| `miss345.dat` | cb03bf06 | 165a988d | 165a988d |
| `miss346.dat` | f9d0698f | b114788a | 30c0def6 |
| `miss347.dat` | 6fd30ac9 | f0a13e4b | 8ecf7fa9 |
| `miss348.dat` | 56093898 | f607b3d8 | f607b3d8 |
| `miss349.dat` | a663fe4f | 9acb1ff5 | e308b63a |
| `miss350.dat` | fc870525 | e4ebdaaf | e4ebdaaf |
| `miss401.dat` | — | 8f32191b | 8f32191b |
| `miss402.dat` | — | 00094bad | 00094bad |
| `miss403.dat` | — | b347ae83 | b347ae83 |
| `miss404.dat` | — | 0e2c6f15 | 0e2c6f15 |
| `miss405.dat` | — | 2660e02d | a220298e |
| `miss406.dat` | — | 88876a64 | 88876a64 |
| `miss407.dat` | — | cd5b6837 | cd5b6837 |
| `miss408.dat` | — | 7580e30b | 876c8cb5 |
| `miss409.dat` | — | acdb6e2c | acdb6e2c |
| `miss410.dat` | — | 007cbbcd | 007cbbcd |
| `miss411.dat` | — | 084e4da8 | 084e4da8 |
| `miss412.dat` | — | 79998704 | 79998704 |
| `miss413.dat` | — | 7bb6de15 | 7bb6de15 |
| `miss414.dat` | — | 29ea4acc | 6be65acc |
| `miss415.dat` | — | eeee8d9a | eeee8d9a |
| `miss416.dat` | — | 68c610c2 | be724047 |
| `miss417.dat` | — | 43f19849 | e17fe1f4 |
| `miss418.dat` | — | 5ed42787 | 5ed42787 |
| `miss419.dat` | — | 9d67eb4f | 9d67eb4f |
| `miss420.dat` | — | f068202c | f068202c |
| `miss421.dat` | — | 8a8e7b9e | 732b9cf9 |
| `miss422.dat` | — | d0d51832 | d0d51832 |
| `miss423.dat` | — | 5bce4cbb | fecba6f1 |
| `miss424.dat` | — | 8b5b90a4 | d6eb2377 |
| `miss425.dat` | — | 481b2a6f | 481b2a6f |
| `miss426.dat` | — | 132225a7 | 5c650470 |
| `miss427.dat` | — | 421b0769 | 421b0769 |
| `miss428.dat` | — | ef87835a | ef87835a |
| `miss429.dat` | — | 8c2d12d4 | a21a7da4 |
| `miss430.dat` | — | 37037328 | d0157c48 |
| `miss431.dat` | — | a67870f8 | a67870f8 |
| `miss432.dat` | — | 70c8bd80 | ba3b8fd8 |
| `miss433.dat` | — | 385bbffd | 385bbffd |
| `miss434.dat` | — | 0b88e4ed | 80aedafe |
| `miss435.dat` | — | 6c85b68e | 6c85b68e |
| `miss436.dat` | — | 7a0c0644 | 83097b51 |
| `miss437.dat` | — | 62587ef5 | f9f348f6 |
| `miss438.dat` | — | 648d245b | 648d245b |
| `miss439.dat` | — | ec69b3eb | 541f26c8 |
| `miss440.dat` | — | fe2c7b2f | fe2c7b2f |
| `miss441.dat` | — | a87c27dd | a87c27dd |
| `miss442.dat` | — | 30a40716 | b4dbac01 |
| `miss443.dat` | — | 9ef982cf | 9ef982cf |
| `miss444.dat` | — | f1229bae | 9cc41291 |
| `miss445.dat` | — | 8d53921b | 8d53921b |
| `miss446.dat` | — | e4675cf2 | aea558cd |
| `miss447.dat` | — | 015492da | be039507 |
| `miss448.dat` | — | 90bda9c8 | 90bda9c8 |
| `miss449.dat` | — | 88b30e14 | 1b92e604 |
| `miss450.dat` | — | 0b66a4af | 0b66a4af |
| `mlogos.dat` | 1d108f39 | 1d108f39 | 1d108f39 |
| `mlosa.dat` | eaa60842 | eaa60842 | eaa60842 |
| `mlosaout.dat` | 2b1299ba | 2b1299ba | 2b1299ba |
| `mlosegam.dat` | 1b88705a | 1b88705a | 1b88705a |
| `mmap.dat` | 3332695a | 3332695a | 3332695a |
| `mmapblk.dat` | 11e5fb5f | 11e5fb5f | 11e5fb5f |
| `mmapout.dat` | 3be94b9c | 3be94b9c | 3be94b9c |
| `mminlogo.dat` | 3281e941 | 3281e941 | 3281e941 |
| `mmulti.dat` | 79a1c38d | 79a1c38d | 319ddde1 |
| `mmultout.dat` | 878c036f | 878c036f | bd616ed1 |
| `moption.dat` | 7b50786b | 7b50786b | 7b50786b |
| `moptout.dat` | 9482a057 | 9482a057 | 9482a057 |
| `mresout.dat` | ac23790c | ac23790c | ac23790c |
| `mresrch.dat` | a92079f6 | a92079f6 | a92079f6 |
| `mscrenup.dat` | 96191654 | 96191654 | 96191654 |
| `mselect.dat` | 3029370d | 3029370d | 3029370d |
| `mselect.pal` | d244791c | d244791c | d244791c |
| `mselout.dat` | c1836b3c | c1836b3c | c1836b3c |
| `mspr-0-d.dat` | — | — | 800ccee8 |
| `mspr-0-d.tab` | — | — | 0ecfe251 |
| `mspr-0.dat` | fa6284e0 | fa6284e0 | — |
| `mspr-0.tab` | 80ffa179 | 80ffa179 | — |
| `mtitle.dat` | c99ee44f | c99ee44f | c99ee44f |
| `multiopt.dat` | — | — | 86bc98c0 |
| `multiout.dat` | — | — | 040fd54e |
| `sample.ad` | e0cbb9d8 | e0cbb9d8 | e0cbb9d8 |
| `sample.opl` | e0cbb9d8 | e0cbb9d8 | e0cbb9d8 |
| `sound-0.dat` | 5ca847bc | afc82c8c | afc82c8c |
| `sound-0.tab` | 52b6464f | 3b0bcac5 | 3b0bcac5 |
| `sound-1.dat` | 54c9d120 | 54c9d120 | 54c9d120 |
| `sound-1.tab` | 0293d8f4 | 0293d8f4 | 0293d8f4 |
| `sound-d.dat` | — | — | a3bb7f92 |
| `sound-d.tab` | — | — | 0c129670 |
| `syngame.xmi` | 85c0c8d9 | 85c0c8d9 | 85c0c8d9 |
