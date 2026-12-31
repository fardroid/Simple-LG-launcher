<p align="center"><img src="docs/brand/logo.svg" alt="Simple LG launcher logo" width="120"></p>

# Simple LG launcher (native)

A native quieter home screen for LG webOS TVs. You get a clock, the weather, your day from Google Calendar, the news and one row of apps, laid over a wallpaper of your own. No ads, no rows of recommendations, nothing that autoplays.

Smooth and fast, with no lag: scrolling the row, stepping between the cards and opening Settings run at the full frame rate the TV gives any app (48 a second on my 43QNED84). The launcher was rewritten from a web page into C++ with SDL and OpenGL ES, drawn straight on the TV's graphics plane, and it fetches the weather, calendars and news itself, without going through the Homebrew Channel.

It began as a fork of [Hearth](https://github.com/rudra-avatar/Hearth) by rudra-avatar. This version adds the calendar, the news, frosted-glass cards, a seven-day forecast, 35 languages and ways to make the launcher the TV's Home.

![Home screen: the clock, the weather with the hourly curve and the calendar in liquid glass, over the app row on its own plate](docs/screenshots/home.jpg)

| | |
|---|---|
| ![Arranging the widgets with the remote: the weather in hand, arrows showing where it can go](docs/screenshots/arrange.jpg) | ![Sizing a widget: the clock's digits grow with its card, the weather shows what its size leaves room for](docs/screenshots/resize.jpg) |
| ![Down from the app row: the TV's quick settings](docs/screenshots/quick-settings.jpg) | ![On a lighter wallpaper the glass follows the picture](docs/screenshots/home-light.jpg) |
| ![Settings: Appearance](docs/screenshots/settings-appearance.jpg) | ![Settings: Home screen, with the check for new versions](docs/screenshots/settings-home.jpg) |
| ![The wallpaper gallery: tick pictures in any folder](docs/screenshots/wallpapers.jpg) | ![How the launcher opens: four ways, each with its pros and cons](docs/screenshots/home-method.jpg) |

## The easy way to install it

Give the link to this repository to Claude Code or Codex and ask it to set the launcher up on your TV. [AGENTS.md](AGENTS.md) walks the agent through every step: installing, making it the home screen and adding your calendars. It checks with you before it changes anything on the TV. You only need a rooted TV and its IP address.

## What's on the screen

- **Clock and date.** A large clock with the weekday and date. Six typefaces, five weights, any size, 12- or 24-hour.
- **Weather** from [Open-Meteo](https://open-meteo.com), no account needed. You see the temperature now, what it feels like, the wind, an hourly curve for the day and seven days ahead. Press ↑ from the app row to step onto the card, then ← → move through the days and the curve redraws for each one. With the Magic Remote you can click a day instead. *Detail* chooses how much it shows: Brief (now only), Usual (and the next days) or Full (and the day by hours).
- **Calendar.** Paste the secret iCal address of a Google Calendar (or any `.ics` link). You can add several, and each gets its own colour. Repeating events, exceptions, moved events and all-day events all work. Step onto it, ← → move through the days, ↑ opens the whole month with a dot under each busy day. The Magic Remote pointer can click through it too.
- **News.** Headlines from Google News for the country you choose, in the launcher's language when that country has an edition in it, and from any RSS or Atom feeds you add. Step onto the card: ↑ ↓ choose a headline, ← → turn the pages, and OK shows the headline with its description and a QR code, so you can read the article on your phone. While you are elsewhere the pages turn by themselves.
- **Quote of the day** from Wikiquote, in the launcher's language. Where the language's Wikiquote has an editors' quote of the day, you get that one. Elsewhere, or on a day the editors left empty, a quote is picked by the date from the page of a well-known writer, poet, thinker or scientist; some languages have a quote of the week, or show the English one.
- **Arrange the widgets with the remote.** Hold OK on a widget and it is in hand: the arrows move it anywhere above the app row, on a grid of 40 px, OK changes its size (the clock's digits fit the card), OK again puts it down. Widgets in the way trade places with it, and Back puts it back where it was. Settings → Widgets → *Arrange them automatically* goes back to the launcher's own layout.
- **Frosted glass.** The cards blur the wallpaper behind them, as much as you like (30 to 100%). They go light or dark together, depending on how bright the picture behind them is, so the text stays readable on any photo. When the wallpaper changes, the glass fades with it. Or no card at all: *Card background* → *Off* puts the words right on the wallpaper, with a shadow. The app row can have a plate of its own (*Row background*), as long as the row and scrolling with it.
- **Sleep timer.** Press OK on the clock and choose 15, 30, 60, 90 or 120 minutes: the TV switches itself off, whatever app is open by then. The clock shows a moon and the minutes left, and so does the screen saver, which also keeps the time, the date and the weather in its corner. OK on the clock again, *Sleep timer* in Quick settings, or Settings → Home screen → *Sleep timer* changes or cancels it. It is the TV's own timer, so it needs webOS to have one (webOS 4 does not).
- **Auto off.** Two settings in Settings → Home screen → *TV power*. *Auto off when idle* is the launcher's: with the remote untouched for 15 or 30 minutes, 1, 2 or 4 hours and no video or sound, the TV switches itself off, in apps too (at first: off). A minute before, it says so, and a button keeps the TV on. Inputs and live TV are left alone, and so is anything the TV does not clearly report as paused or stopped. *Auto Power Off (LG)* is LG's own setting (2 to 8 hours), shown where the TV has it.
- **Quick settings.** Press ↓ from the app row: picture mode, sound mode, running apps, the sleep timer, auto off, screen off and the TV's full settings, without leaving the home screen.
- **LG Home and the TV's settings are tiles like any other**: hold OK to move or hide them; hidden ones come back in Settings → Apps, at the end of the list. Quick settings open the TV's settings either way.
- **The Magic Remote's pointer can be switched off** in the launcher (Settings → Home screen → *Magic Remote pointer*). OK then always acts on the selected item, and the wheel still scrolls. Other apps keep the pointer.
- **Navigation sound** (Settings → Home screen, off by default): a soft click when the arrows move the selection.
- **Running Apps.** Press ↓ from the app row and choose *Running Apps* in Quick settings: the apps of your app row that are running, with their icons. OK closes one at once; *Close all apps* asks first, then closes them all together. The TV's own parts (Live TV, the inputs, LG Home, AirPlay, its settings) are never listed. Holding OK on an app's tile offers *Close app* too. LG's TVs keep some apps (YouTube, Netflix, LG Channels) loaded in the background by themselves, so these can come back a little later. Needs root access through the Homebrew Channel.
- **Wallpaper.** One picture or a slideshow, from a USB stick, the TV's own storage or a collection of 97 pictures to download (mountains, nature, space and abstract), with shuffle and an interval from 10 seconds to an hour.
- **Pixel shift for OLED.** Everything moves a few pixels once a minute, the clock on the screen saver too, so nothing stays on the same pixels for hours. On by itself when the TV's model name says OLED.
- **Icon style** (Settings → Appearance → *Icon style*, or on the phone page). *As they are*, or only the logos in one colour on tiles that are all the same: *Dark tiles*, *Light tiles*, *Theme colour* (the logos in the theme's colour) and *Glass*, tiles of the widgets' own glass, frosted or liquid, as *Glass* and *Frost* are set. The inputs, LG Home and the TV's settings follow the style too. The launcher works the logo out of the app's icon by itself; an icon with no logo in it (a photo, say) stays as it is, and on the phone page any tile can keep its own colours or be given another icon.
- **Set up from a phone** (Settings → Home screen → *Set up from a phone*). The TV shows a QR code; the page it opens in the phone's browser looks like the TV's Settings, over the same wallpaper. There you paste calendar links and news feeds, find the city, choose the wallpaper collections and how often they change, send your own photos, reorder, hide and rename the apps and inputs, give them your own icons, add websites as tiles, save or restore a copy of the settings, and do what Settings → Home screen does on the TV: the language, the way the launcher opens, new versions, a reset, a restart of the TV. The TV's questions show on both, and either answers. No app to install and no PIN: the page works only while that screen is open on the TV.
- **35 languages.** Azerbaijani, Belarusian, Bulgarian, Catalan, Chinese (Simplified), Croatian, Czech, Danish, Dutch, English, Estonian, Finnish, French, German, Greek, Hungarian, Indonesian, Italian, Japanese, Korean, Latvian, Lithuanian, Norwegian, Polish, Portuguese, Romanian, Russian, Serbian, Slovak, Slovenian, Spanish, Swedish, Turkish, Ukrainian and Vietnamese. The translations are machine-made by an LLM, so some phrases may sound unnatural; corrections are welcome. Polish started from [DriftEngineer](https://github.com/DriftEngineer)'s translation, thank you! The launcher follows the TV's language by default (English when the TV speaks another one); Settings → Home screen → Language opens the list, with the TV's language and those of its country first.

## What you need

- An LG TV with webOS, **rooted** with the [Homebrew Channel](https://www.webosbrew.org/). Rooting depends on the model and firmware; webosbrew.org keeps track of what works where.
- For installing over SSH (optional): SSH turned on in the Homebrew Channel's settings, and a computer on the same network.
I use it every day on an LG 43QNED84A6C (2025, webOS 25, internal release 10.3). Making it the home screen has only been tried on webOS 25.

| TV | webOS | How it opens | Tried by |
| --- | --- | --- | --- |
| 43QNED84A6C | 25 (10.3) | Home app, Swap, Home Chooser | me |

Another TV? [Tell me how it works there](https://github.com/fardroid/Simple-LG-launcher/issues/new?template=compatibility.yml), also when all is well: a few questions, about two minutes, and it goes into this table.

I have only tried it on a rooted TV. What needs root is greyed out in Settings, with the reason.

## Installing it

Download `tld.my.simplelauncher_<version>_arm.ipk` from [Releases](https://github.com/fardroid/Simple-LG-launcher/releases) for A) and C).

### A) Over SSH

Needs SSH turned on in the Homebrew Channel's settings. In the commands below, replace `<version>` with the one in the file's name, and `<tv-ip>` with your TV's address (TV Settings → Network → your connection), for example `192.168.1.50`: then `root@<tv-ip>` becomes `root@192.168.1.50`. Open a terminal in the folder where you downloaded the package and run two commands.

Copy the package to the TV:

```bash
scp -O tld.my.simplelauncher_<version>_arm.ipk root@<tv-ip>:/tmp/
```

Install it (one line, copy it whole):

```bash
ssh -tt root@<tv-ip> "luna-send -w 60000 -i luna://com.webos.appInstallService/dev/install '{\"id\":\"com.ares.defaultName\",\"ipkUrl\":\"/tmp/tld.my.simplelauncher_<version>_arm.ipk\",\"subscribe\":true}' | grep -E 'installed|errorText' | head -1"
```

When it is done it prints a long line that contains `"state":"installed"`. Then open Simple LG launcher from the TV's app list.

### B) From the Homebrew Channel

In the Homebrew Channel, open Settings and add this repository:

```
https://raw.githubusercontent.com/fardroid/Simple-LG-launcher/main/repo/apps.json
```

Simple LG launcher then shows up in the app list; install it from there.

### C) From a file

Install the `.ipk` with [webOS Dev Manager](https://github.com/webosbrew/dev-manager-desktop) or `ares-install`.

### Coming from version 1

Install the latest version over it, the same way you updated before. It keeps the same app ID, so your settings, calendars, hidden apps and the way it opens on Home all carry over by themselves on its first start. Nothing to run by hand.

### Updates: once you turn it on, nothing more to install by hand

Settings → Home screen → About → **Check for new versions**. With it on, the launcher looks on GitHub once a day for a newer version. When there is one, a note appears on the home screen and an *Update* tile in the row. Press it: the launcher downloads the package, checks it against its SHA-256 checksum and installs it through the TV's own installer, then opens again in the new version. Nothing is downloaded or installed until you ask. No SSH, no `.ipk`, no computer. The row under the switch checks right away. Installing needs root (the Homebrew Channel).

### webOS 26: Homebrew Channel 0.8.0 or newer

webOS 26 no longer lets apps use the command service of Homebrew Channel 0.7.3, so even on a rooted TV the launcher gets *"Denied method call "exec" for category "/""*: everything that needs root stays greyed out, and the list of apps and inputs cannot be read (webOS 26 does not give it to apps directly either). Homebrew Channel [0.8.0](https://github.com/webosbrew/webos-homebrew-channel/releases/tag/v0.8.0) fixes this ([issue 255](https://github.com/webosbrew/webos-homebrew-channel/issues/255)): update it, and nothing else is needed.

If you stay on 0.7.3, run this once, over SSH on the TV:

```bash
sh /media/developer/apps/usr/palm/applications/tld.my.simplelauncher/tools/webos26-access.sh install
```

It adds one permission to the launcher (the group `org.webosbrew.hbchannel.service.group`, which the Homebrew Channel's own app has) and reopens it. webOS writes that permission file again on every install or update, so the script also leaves a small watcher running (started at each boot from the Homebrew Channel's startup folder): after an update it adds the permission back by itself, so updates from Settings keep working. Before uninstalling the launcher, run it with `remove`. On webOS 25 and older it does nothing. The fix is from [Hearth](https://github.com/rudra-avatar/Hearth) (by ganondorft); I have no webOS 26 TV to try it on.

## Making it the home screen

On the TV: Settings → Home screen → **How the launcher opens**. It lists four ways, each with how it works and its pros and cons; OK on a way asks to confirm (Cancel or Switch), then switches. The way that was on is switched off first, and if the new one does not take, the old one comes back. No SSH needed.

**1. Home app** (the one I use on webOS 25). webOS lets you choose which app is Home, the way a computer lets you choose its browser: the launcher declares itself a Home app (`appCategory: ["home"]`) and is chosen with the TV's own `setDefaultApp`. The Home button and Back out of the last app then open the launcher. The Home app does not decide what opens when the TV is switched on: the TV's boot manager does, by why it was switched on (`firstAppByPowerOnReason` in `/etc/palm/bootd.json`), and otherwise it opens LG Home by its ID or the last input. It reads `/var/luna/preferences/bootd.json` instead when that file is there (LG's own override, which [Hearth](https://github.com/rudra-avatar/Hearth) uses for *When the TV turns on, open…*). This way puts a copy of LG's file there with the power button, the TV's own button, the plug and a cold start sent to the launcher, so the TV opens it straight away, behind its own start-up cover. It takes effect from the TV's next full start. LG's *start with Home* is left as you set it. When the last app closes (or a long press of Back closes one), the TV's app manager opens its *idle app*, which the TV's system profile names, not the Home app: LG Home. This way names the launcher there too, with a file in `/var/webos-profile/override/` (LG's own way to change the profile), so the launcher opens with no LG Home before it; switched off, the file goes and LG Home is the idle app again at once. Where the TV has no such profile, nothing is changed and the launcher still opens itself over LG Home. A small watcher still opens the launcher if LG Home comes up some other way. Nothing of LG's is replaced (the copy is only read while it is there), and LG Home stays on its own tile. Things to know:

- Only on TVs that offer the choice: webOS 25 and newer, and webOS 4.5 and 5. On webOS 4.5 and 5 it is one setting of the TV (the one LG's own *Home Style* writes), as [Home Chooser](https://github.com/webosbrew/home-chooser) and Hearth do it: the Home button opens the launcher, and switching the TV on stays as it was. I have no such TV: it is checked by tests only.
- After standby the launcher starts from scratch when you press Home, in 2–3 seconds.
- Up to 2.2.2 this way switched *start with Home* off, and after a full start (the plug, a power cut) the TV came back on its last HDMI input even when the launcher was on the screen. 2.2.3 puts the setting back as it was, once, and then leaves it alone.
- The copy is made only from the LG file this version knows; after a firmware update that changes LG's file, the copy is left out and LG Home shows first again until a launcher update knows the new file.
- Up to 2.2.0 this way named the launcher as the TV's last input, so that waking up opened it, and kept it loaded through standby by restarting the app manager at every full start. Both are gone: with the launcher as the last input, a full restart left the HDMI inputs and Live TV black ("no signal") until the next restart ([issue 16](https://github.com/fardroid/Simple-LG-launcher/issues/16)), and the restart of the app manager opened the launcher over Live TV half a minute into a start.
- The TV reads its start-up rules only at a full start and keeps them until the next one (it has no way to read them again), so taking ours out works from the next full start. That is why switching this way *Off* asks whether to restart the TV now (until then it still opens the launcher when switched on), and why *Reset the launcher* and *Uninstall the launcher* end with a restart when the TV has our rules in memory (the question says so). A mark in `/tmp`, written at each full start while the rules are there, tells; `/tmp` is emptied at every full start.
- After switching this way on, the home screen shows *Restart the TV to apply all start-up settings* (a red dot) until the TV has read the start-up rules at a full start, and the switch itself asks whether to restart now.
- If you uninstall the launcher in another way while this is on, the watcher for an uninstall (below) sees it go within seconds, takes everything back and restarts the TV at once. If it was uninstalled while nothing watched, the next full start shows LG's store with "Content unavailable" (the TV does not fall back to its last input for an app that is gone) for a while, then the check takes everything back and restarts the TV once.
- Before updating the TV's firmware, switch this way off and restart the TV once. An update can change LG's start-up rules (the launcher then makes its copy again from the new file, or leaves it out) and can take root away, and without root nothing of the launcher runs to take an old copy out. Without SSH, only a factory reset of the TV clears it then.
- The method is from [Lumen](https://github.com/ammar027/lumen-webos).

**2. Swap** (for TVs that can't choose a Home app). A small folder is mounted over LG Home's app folder: in it are links to the launcher's program and a manifest with LG Home's ID, so the TV starts the launcher thinking it is LG Home. Nothing on the read-only system is changed (it all lives in memory), and *Off* undoes it. Switching the TV on shows what was on before; when that was the launcher, it opens straight away. The method comes from [Luma](https://github.com/ecklf/lg-luma) and [Glasshouse](https://github.com/rorygallagher2024/glasshouse).

On webOS 6, 22, 23 and 24 the Swap works in another way, because the TV cannot read a changed app folder again there: LG Home's program is covered (in memory only) by a small script that opens the launcher (`tools/homegate.sh`). The way is the one of [Home Chooser](https://github.com/webosbrew/home-chooser/blob/main/docs/home-gate.md) and [Homebar](https://github.com/rawinek/webos-homebar). The TV's app manager is never restarted, which is what cost other launchers the sound over HDMI or the picture. When you switch it on, the launcher checks that Home really opens it and puts LG Home back if not. I have no such TV: it is checked by tests only, so please report how it goes.

**3. Helper.** A small script on the TV watches for LG Home and opens the launcher over it, from the moment the TV starts. Nothing is mounted or replaced, but LG Home can flash for a moment, and the script keeps running. Switching the TV on shows what was on before; the launcher is never opened over an input or Live TV.

**4. Off.** The launcher is an ordinary app with its own tile; Home opens LG Home.

**With [Home Chooser](https://github.com/webosbrew/home-chooser)**, webosbrew's app for choosing what the Home button opens: this launcher is in its list, nothing to set up. While a launcher is chosen there, this one or another, *How the launcher opens* says so and which one, and OK on that row opens Home Chooser. The launcher's own ways cannot be switched on meanwhile, as both would write the same settings of the TV. One that was on already is marked, and can be switched off there. (Tried on webOS 25 with Home Chooser 0.3.0.)

**Reset and removal** (Settings → Home screen):

- *Reset the launcher*: everything as just installed. Every way is switched off (the TV's settings as they were), and the launcher's data (settings, caches, the collection's photos) and your own files it used (the calendar links `calendar.txt` and `cals`, the `wallpapers` folder, the web version's settings) are deleted; then the launcher starts again. Without root only its own data goes (there is no way on and no calendar file then), and it closes: open it again from its tile.
- *Uninstall the launcher* (root): every way off, the launcher uninstalled, then everything it put on the TV deleted, with the data and your files. Nothing of it is left. These two rows are drawn in red, with their glyphs, and their question's button too.
- *Delete the data when the launcher is uninstalled* (on at first; root): for an uninstall in any other way. On: at the TV's next full start everything goes as with the button. Off: only what the TV needs to work as before is taken back (the ways, the start-up rules, the start-up links and the ways' folders); the data, the calendar links and the wallpapers stay.

**The check for an uninstall** is one script (`tools/guard.sh`), and at a full start exactly one start-up script runs it: while a way (or the webOS 26 access) is on, that way's own start-up script, which hands over to it when the launcher's folder is empty; while none is on and *Delete the data* is on, its own start-up link; with both off, nothing of the launcher runs at start-up. It looks three times, 15 s apart; each look waits for the TV's whole list of apps (the app manager answers with LG Home in it) and asks whether the launcher is in it and whether its folder has its `appinfo.json`. Only "gone" three times running counts, so an update (which replaces the app in a few seconds) or a slow start (the apps folder can come late) never does. While the Home app way or the Swap is on, a small watcher (`guard.sh watch`, started by the way's start-up script and by the launcher) also looks every 5 s whether the launcher's `appinfo.json` is still there, and runs the check as soon as it is not: an uninstall in any other way is taken back at once, not at the next full start (with the Swap, Home works again right away; with the Home app way the TV restarts, see above). With the Helper or the webOS 26 access only, there is no watcher: without the launcher they do nothing, and the check at the next full start takes them back. It ends by itself when neither of the two ways is on, then takes everything back as above, puts back what `tv-tweaks.sh` changed when the data goes, and deletes itself last. If the native build of the launcher is still installed, the calendar links and the wallpapers stay. Hearth's start-up scripts remove themselves the same way.

Without root none of this can run: the rows that need it are greyed out, and an uninstall in the TV's own way leaves the launcher's folder with its data. The scripts behind these ship with the app (`tools/` in its folder); `sh tools/homemode.sh status` and `set none | default | mount` do the same from SSH.

**Optional: a lighter TV** ([tools/tv-tweaks.sh](tools/tv-tweaks.sh)). It stops LG Channels and the browser from preloading, which leaves more memory free so the TV unloads the launcher less often. It also turns off LG's promotions, sports alerts, recommendations and Live Plus (the TV recognising what is on screen). It saves the old values first, so `restore` undoes everything: `sh tv-tweaks.sh apply | restore | status`. The ideas are from [webos-debloat](https://gist.github.com/lucataco/7c303b443934008a9031a55cfca552ec) by lucataco.

## Calendars

In Google Calendar on a computer, open Settings, choose the calendar, and copy **Secret address in iCal format**. Then on the TV, open Settings → Widgets → Calendars → *Add a link*.

Typing a long link with the remote is no fun. You can put the links in a file on the TV instead, one per line, and choose *Read the list from a file*:

```bash
ssh root@<tv-ip> 'cat > /media/developer/calendar.txt' < my-calendars.txt
```

A folder of `.ics` files (`/media/developer/cals/`) works as well. Or use *Set up from a phone* (Settings → Home screen) and paste the links there: it also says where to find them in Google Calendar, Apple iCloud and Outlook. Any calendar that gives an iCal link will do.

On the home screen, press ↑ until the calendar is selected: ← → move through the days, and ↑ once more opens the month view. OK jumps back to today. With the Magic Remote you can simply point and click: the arrows on the card or a day in the strip.

The secret address gives read access to that calendar to anyone who has it. It is only stored on the TV and only sent to Google. Don't commit it anywhere.

## News

Settings → Widgets → News. *Google News* shows the top stories of a country; *Country* picks it. At first it is the TV's own country when Google News has an edition there in the launcher's language, otherwise the country of that language (Germany for German, Poland for Polish and so on). Google News has no edition in Azerbaijani, Belarusian, Croatian or Danish: with these languages the news is that of the TV's country when it has an edition, otherwise the American one in English. *Your feeds* takes the address of any RSS or Atom feed, typed with the on-screen keyboard (up to eight). You can turn Google News off and keep only your own feeds. The launcher fetches the feeds itself, so the news works without root too.

## Quote of the day

Settings → Widgets → Quote of the day. The quote comes from [Wikiquote](https://wikiquote.org) in the launcher's language and changes at midnight. In languages without an editors' quote of the day (Russian, German, French, Japanese), the launcher asks [Wikidata](https://www.wikidata.org) once a month for about 400 well-known authors who have a page there, then picks an author and a quote from their page by the date. Bulgarian and Romanian have a quote of the day; Czech, Hungarian, Lithuanian, Serbian, Slovak and Swedish have a quote of the week. The other languages added in 2.7.1 show the English quote, and so do these when their page has none.

## Wallpapers

Settings → Wallpaper → Picture opens a gallery of USB drives and the TV's storage (`/media/developer`): folders and pictures as tiles, each picture with its preview. OK ticks pictures, in any folders, and leaving the gallery shows them (one picture, or a slideshow of the ticked ones); the *Slideshow* tile plays a whole folder. JPG or PNG at 1920×1080 to 3840×2160 work best. Anything over 8 MB or 25 megapixels is skipped, with a message.

**The collection.** The gallery's first place after the default background is *Collection*: 84 photos of mountains, nature and space from Wikimedia Commons, under open licences, and the thirteen abstract pictures of the [`wallpapers`](wallpapers) folder, all at 1920×1080 (a photo is about 1 MB). A new installation starts with all the mountains as a slideshow: one of them comes in the package and shows at once, the other 28 (about 30 MB) download in the background at the first start. Untick them in the gallery, or choose the default background, and they are deleted. Nothing else is downloaded until you tick it. OK ticks a picture at once and it downloads in the background; the first tile of each group, *Choose all*, ticks the whole group (OK on it again clears it), and ticks in different groups and folders make one slideshow. You can leave the gallery straight away: the pictures go on downloading one after another, the slideshow takes each in as it comes, and after a restart the launcher finishes what was left. When you leave the gallery, the collection's pictures that are not part of the wallpaper are deleted, so the TV keeps only the ones in use. The authors and licences of the photos are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md#wallpaper-collection).

The [`wallpapers`](wallpapers) folder has the thirteen abstract ones: soft gradients, dunes, auroras and a sea at dawn, all drawn for this launcher and free to use. They are in the collection too; to copy them all to the TV instead:

```bash
ssh root@<tv-ip> mkdir -p /media/developer/wallpapers
scp -O wallpapers/*.jpg root@<tv-ip>:/media/developer/wallpapers/
```

## Privacy

For the weather the launcher sends the coordinates of your city to Open-Meteo, plus whatever you type into the city search. The calendar links and the news feeds are fetched by the TV directly (Google News learns the country and the language you chose). The quote of the day comes from Wikiquote and Wikidata, which learn only the language. With *Check for new versions* on, the TV reads a small file from GitHub once a day; the wallpaper collection's list, previews and photos come from GitHub too (the mountains at the first start, the rest when you open or tick them). Nothing else leaves the TV, and there is no tracking of any kind.

*Set up from a phone* is a page the TV itself serves on your home network (port 8788), over plain HTTP, and only while its screen is open on the TV: anyone in the same network can open it then, so do not use it on a network you share with strangers. Once the screen is closed the page only says so. Your calendar links are never shown on it, except in the copy of the settings you save. The phone loads the collection's previews from GitHub, and the TV asks a website you add for its icon.

## Credits

- [Hearth](https://github.com/rudra-avatar/Hearth) by rudra-avatar, which this is a fork of (and the idea for the pixel shift). If you'd rather have the original (more fonts, a recent apps panel, a quiet mode, no calendar), go there.
- [partridgeworks/webos-launcher](https://github.com/partridgeworks/webos-launcher), which Hearth itself grew out of.
- [Lumen](https://github.com/ammar027/lumen-webos), for the official way to be the TV's Home app, and [openhome-webos](https://github.com/devic021/openhome-webos), for waking up into it (used up to 2.2.0).
- [Luma](https://github.com/ecklf/lg-luma) and [Glasshouse](https://github.com/rorygallagher2024/glasshouse), for the way to take LG Home's place, and Luma for the start-up picture.
- [Home Chooser](https://github.com/webosbrew/home-chooser) by webosbrew and [Homebar](https://github.com/rawinek/webos-homebar) by rawinek, for the Swap on webOS 6 to 24, and Home Chooser for the Home app way on webOS 4.5 and 5.
- [webos-debloat](https://gist.github.com/lucataco/7c303b443934008a9031a55cfca552ec) by lucataco, for the TV tweaks.
- [SDL-webOS](https://github.com/webosbrew/SDL-webOS) and the [native toolchain](https://github.com/webosbrew/native-toolchain) by webosbrew, [nlohmann/json](https://github.com/nlohmann/json), [pugixml](https://pugixml.org) and [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Nayuki.
- [Open-Meteo](https://open-meteo.com) for the free weather, and the [webOS Homebrew](https://www.webosbrew.org/) project, without which none of this would run.

[CHANGELOG.md](CHANGELOG.md) has the history, the web version's (the last one is tagged `v1.10.1`) and Hearth's included. Fonts and other bundled material are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). MIT licence, see [LICENSE](LICENSE). Not affiliated with LG Electronics; "LG" and "webOS" are their trademarks.
