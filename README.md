# Batman Arkham Origins · Acessibilidade

Mod experimental para PC. Use a sua cópia do jogo e mantenha bancos de legendas, texturas, capturas, pacotes e binários fora do Git. Os testes de campanha foram feitos no Linux com Proton. A cobertura é parcial.

## Preparação

Este projeto ocupa `games/HelenBatmanOrigins` no HelenHook. Para obter os projetos nas versões compatíveis, clone o HelenHook com `git clone --recurse-submodules`. Em um clone existente, use `git submodule update --init --recursive`. O alvo Win32 depende dos adaptadores de Asylum, City e Origins. Knight usa um auxiliar x64 e Direct3D 11.

Gere os bancos localmente com o importador C# em `tools/HelenCaptions` do HelenHook. Os caminhos dos exemplos são ilustrativos. Execute os comandos a partir da raiz do HelenHook e use uma pasta isolada para os testes. Não copie arquivos para a pasta da Steam.

## Origins single-player subtitles

The current profile targets the Steam Win32 executable in build 243683. It uses the HelenHook DInput8 proxy, the live Win32 host, the game's GFx subtitle wrappers and the shared Direct3D 9 caption panel. The profile needs no scripts or worker. Keep the original Steam folder intact.

## Staging

Build HelenGameHook with HelenStartupScripts, HelenLiveScripts and HelenProtonWorker enabled for Proton. Use the matching Win32 startup proxy. Stage the profile in a new directory, using the read-only installed game executable and a HelenCaptions database. The staging command checks the executable digest and the catalog identity. Keep generated packs local because the database contains game dialogue.

```powershell
python -B C:\dev\helenhook\games\HelenBatmanOrigins\stage_origins.py 'E:\steam\steamapps\common\Batman Arkham Origins\SinglePlayer\Binaries\Win32\BatmanOrigins.exe' C:\dev\helenhook\tools\HelenCaptions\output\origins-multilingual.db <new-output-directory> --hud en --language pt-BR
```

For pack 04, build GameAccessibility with `npm.cmd run build` in `C:\dev\helenhook\tools\GameAccessibility` after installing its dependencies. Supply a portable profile by itself instead of the two legacy language flags. Run from the repository root and choose a fresh destination.

```powershell
python -B games\HelenBatmanOrigins\stage_origins.py 'E:\steam\steamapps\common\Batman Arkham Origins\SinglePlayer\Binaries\Win32\BatmanOrigins.exe' C:\dev\helenhook\tools\HelenCaptions\output\origins-multilingual.db C:\dev\helenhook\output\origins-243683\pack04 --profile tools\GameAccessibility\examples\profiles\legendas.json
```

Pack 04 keeps an English HUD and maps caption language, size, speaker names, speaker colors and opacity. The plan records the resolved settings. Use the matching v4 host and restart to load changes. The legacy command still stages pack 03 with its fixed style. On Proton the game reached the title screen and loaded the v4 catalog. Configuration readback verified the five requested values. A separate two-channel D3D9 test rendered a translated Blackgate line with style changes. The earlier gameplay captures below use the older pack.

Use the generated directory, HelenGameHook.dll and dinput8.dll together in the isolated copy's Win32 directory. The gameplay test used Proton Experimental and `-windowed -ResX=1280 -ResY=720 -nosplash -nolauncher -d3d9 -language=INT`. Leave native subtitles enabled. Match the voice banks installed by Steam. With only English (US) installed, forcing POR produced Portuguese menus and movie subtitles but no gameplay text on the two HUD channels.

## Language selection

The verified package at `C:\dev\helenhook\output\origins-243683\pack03` uses an English HUD and Brazilian Portuguese captions. The game still loads English voices. Set `--hud en --language en` for English. Omitting both settings retains automatic native matching for English and Portuguese. The pack uses HelenHook's persisted integer settings. Existing overrides take precedence over pack defaults on the next launch. Edit the two keys only while the game is closed.

| Setting | Purpose |
| --- | --- |
| `origins.hudLanguage` | Language of the original text sent by the game |
| `origins.captionLanguage` | Language displayed by the mod |

Both use 1 for pt-BR, 2 for en, 3 for fr, 4 for it, 5 for de, 6 for es-ES, 7 for es-419, 8 for pl, 9 for ru, 10 for ja and 11 for ko. A caption setting of zero follows the HUD. A HUD setting of zero requires the caption setting to be zero too.

The adapter matches the source label and text before selecting the destination in the same event. Single phrases pair directly. Multiple phrases must have equal counts and matching start times. The original HUD retains unaligned, missing or conflicting translations. A match uses the game's actual subtitle lifetime. There is no translation service or audio substitution.

The PT-BR Proton run recorded 25 selections including repeats for Batman, Diretor Joseph and Bandido. The 22 native submissions during the capture were all empty clears. See `C:\dev\helenhook\output\origins-243683\blackgate-pt-br.log`. The separate D3D9 tests compare English-to-Portuguese and Portuguese-to-English pixels with native rendering of each translated cue. Extra locales have catalog tests only. Verify actual font support, especially for Japanese and Korean, before claiming in-game coverage.

## Playback and scope

The two pack bindings receive an FString before the HUD makes its local copy. The adapter collapses whitespace and looks up the selected phrase in both languages. It holds immutable cues indexed by displayed wording. If a repeated phrase has conflicting names or colors the panel omits the label. Unknown phrases pass to the native interface. Only a successfully painted match with a known viewport returns an empty replacement argument. An empty submission clears the previous caption. The current styling enables names, colors and 75% black backing with a font height of one twenty-sixth of the viewport. Menu controls and the other graphics backends still need integration.

Blackgate sends a localized speaker prefix and the body together on channel 1, repeatedly while a subtitle is active. The index accepts the bare body or its exact catalog speaker followed by a colon and the body. It never strips an arbitrary prefix. Repeated unknown submissions log once per continuous phrase. Rebuild the database with the HelenCaptions Origins importer to use each locale's FRONTEND CharacterNames table. Numbered IDs such as Prison Officer 2 are necessary for matching the actual label Prison Guard. The Portuguese table lacks Mister Freeze for two cues.

OriginsPanelTests exercises both channels directly under Proton with English and Portuguese phrases, including a second phrase at 10,113 ms. It checks nonblack D3D9 pixels, identical coverage with and without the Batman prefix, rejection of an unrelated label, clearing and unknown text.

The English Blackgate run recorded 22 selections on channel 1, including repeated lines and a resumed line. Batman, Warden Joseph and Mobster appeared with a single caption panel. Pausing during Joseph's optional dialogue removed the panel and resuming restored his line. All 19 handoffs to the native HUD were empty strings. The evidence is in `C:\dev\helenhook\output\origins-243683\blackgate.log` and `C:\dev\helenhook\output\origins-243683\capturas`. The panel overlaps the saving indicator at 1280 by 720. Check interruptions, map changes and a Portuguese voice installation before expanding the coverage claim.

The temporary startup-video test played the opening through the logo player. No dialogue reached either HUD entry point there. The original logo files and the isolated configuration were restored. The optional HelenCaptions movie tracks still need a real movie clock. The startup player test alone does not establish campaign behavior.
