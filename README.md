<p align="center"><img src="docs/brand/logo.svg" alt="Simple LG launcher logo" width="120"></p>

# Simple LG launcher

A quieter home screen for LG webOS TVs. You get a clock, the weather, your day from Google Calendar, the news and one row of apps, laid over a wallpaper of your own. No ads, no rows of recommendations, nothing that autoplays.

It is a native app, written in C++ with SDL and OpenGL ES, and runs at 60 frames a second on my 43QNED84. It began as a fork of [Hearth](https://github.com/rudra-avatar/Hearth) by rudra-avatar.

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

- **Clock and date.** Six typefaces, five weights, any size, 12- or 24-hour.
- **Weather** from [Open-Meteo](https://open-meteo.com), no account needed: the temperature now, what it feels like, the wind, an hourly curve and seven days ahead. ← → on the card move through the days. *Detail* chooses how much it shows.
- **Calendar** from any iCal link (Google, Apple iCloud, Outlook), several at once, each in its own colour. ← → move through the days, ↑ opens the month. [How to add one](#calendars).
- **News** from Google News and from up to eight RSS or Atom feeds of your own. ↑ ↓ choose a headline, ← → turn the pages, OK shows it with a QR code to read the article on your phone.
- **Quote of the day** from Wikiquote, in the launcher's language. Some languages have a quote of the week instead, or show the English one.
- **Widgets where you want them.** Hold OK on a widget: the arrows move it, OK changes to its size, OK again puts it down, Back undoes. Settings → Widgets → *Arrange them automatically* goes back to the launcher's own layout.
- **Frosted or liquid glass.** The cards blur the wallpaper behind them, from not at all to 100%; liquid glass also bends it at their edges. They go light or dark with the picture, so the text stays readable. *Card background* → *Off* puts the words right on the wallpaper.
- **Icon style.** The icons as they are, or only their logos in one colour, on dark, light or glass tiles or in the theme's colour.
- **Apps, inputs and websites in one row.** Hold OK on a tile to move, hide or close it. Hidden ones come back in Settings → Apps. Websites are added from the phone.
- **Wallpapers.** One picture or a slideshow, from a USB stick, the TV's storage, your phone or a collection of 97 pictures. [More](#wallpapers).
- **Screen saver.** After 2 to 60 minutes without a key only the wallpaper stays, slowly moving, with the time, the date and the weather in a corner.
- **Quick settings.** ↓ from the app row: picture mode, sound mode, running apps, sleep timer, auto off, screen off and the TV's full settings.
- **Running Apps** (in Quick settings; needs root). Closes the apps of your row that are running, one by one or all together. The TV loads some apps, such as YouTube and Netflix, in the background by itself, so these can come back.
- **Sleep timer.** OK on the clock: the TV switches off after 15 to 120 minutes, whatever app is open. It is the TV's own timer, and webOS 4 does not have one.
- **Auto off when idle** (Settings → Home screen → *TV power*). Switches the TV off after 15 minutes to 4 hours without the remote, video or sound, in apps too. It warns a minute before, and leaves inputs and live TV alone. LG's own *Auto Power Off* is next to it, where the TV has it.
- **Set up from a phone** (Settings → Home screen). The TV shows a QR code, and the phone's browser opens a page with the launcher's settings. Good for everything that is slow with a remote: calendar links, news feeds, your own photos, the order, names and icons of the apps, a copy of the settings. No app to install.
- **Pixel shift for OLED.** Everything moves a few pixels once a minute. On by itself on OLED TVs.
- **Small things:** the Magic Remote's pointer can be switched off in the launcher, and there is a soft navigation sound if you like (both in Settings → Home screen).
- **35 languages.** The launcher follows the TV's language, or the one you choose in Settings → Home screen → *Language*. The translations are machine-made, so corrections are welcome. Polish started from [DriftEngineer](https://github.com/DriftEngineer)'s translation, thank you!

## What you need

- An LG TV with webOS, **rooted** with the [Homebrew Channel](https://www.webosbrew.org/). Rooting depends on the model and firmware; webosbrew.org keeps track of what works where. I have only tried the launcher on a rooted TV. What needs root is greyed out in Settings on other TVs, with the reason.
- On webOS 26, Homebrew Channel **0.8.0 or newer** ([why](#webos-26-with-an-older-homebrew-channel)).
- For installing over SSH: SSH turned on in the Homebrew Channel's settings, and a computer on the same network.

| TV | webOS | How it opens | Tried by |
| --- | --- | --- | --- |
| 43QNED84A6C | 26 (11.2) | Home app, Swap, Helper | me |
| 43QNED84A6C | 25 (10.3) | Home app, Swap, Home Chooser | me |

Another TV? [Tell me how it works there](https://github.com/fardroid/Simple-LG-launcher/issues/new?template=compatibility.yml), also when all is well: a few questions, about two minutes, and it goes into this table.

## Installing it

Choose one of the three ways. All of them also update an older version, and your settings stay.

### A) From the Homebrew Channel

In the Homebrew Channel, open Settings and add this repository:

```
https://raw.githubusercontent.com/fardroid/Simple-LG-launcher/main/repo/apps.json
```

Simple LG launcher then shows up in the app list; install it from there.

### B) Over SSH

Download `tld.my.simplelauncher_<version>_arm.ipk` from [Releases](https://github.com/fardroid/Simple-LG-launcher/releases) and open a terminal in that folder. In the commands, replace `<version>` with the one in the file's name and `<tv-ip>` with your TV's address (TV Settings → Network → your connection), for example `192.168.1.50`.

Copy the package to the TV:

```bash
scp -O tld.my.simplelauncher_<version>_arm.ipk root@<tv-ip>:/tmp/
```

Install it (one line, copy it whole):

```bash
ssh -tt root@<tv-ip> "luna-send -w 60000 -i luna://com.webos.appInstallService/dev/install '{\"id\":\"com.ares.defaultName\",\"ipkUrl\":\"/tmp/tld.my.simplelauncher_<version>_arm.ipk\",\"subscribe\":true}' | grep -E 'installed|errorText' | head -1"
```

When it is done it prints a long line that contains `"state":"installed"`. Then open Simple LG launcher from the TV's app list.

### C) From a file

Download the `.ipk` from [Releases](https://github.com/fardroid/Simple-LG-launcher/releases) and install it with [webOS Dev Manager](https://github.com/webosbrew/dev-manager-desktop) or `ares-install`.

### Updates

Once a day the launcher looks on GitHub for a newer version. When there is one, an *Update* tile appears in the row. Press it, and the launcher downloads the package, checks its SHA-256 checksum, installs it and opens again. Nothing is downloaded until you ask. Installing this way needs root. To switch the check off: Settings → Home screen → *Check for new versions*.

### webOS 26 with an older Homebrew Channel

webOS 26 does not let apps use the command service of Homebrew Channel 0.7.3, so the list of apps stays empty and everything that needs root is greyed out. Update the Homebrew Channel to [0.8.0](https://github.com/webosbrew/webos-homebrew-channel/releases/tag/v0.8.0) or newer, and nothing else is needed.

If you have to stay on 0.7.3, run this once on the TV, over SSH:

```bash
sh /media/developer/apps/usr/palm/applications/tld.my.simplelauncher/tools/webos26-access.sh install
```

It gives the launcher the missing permission and leaves a small watcher running, because webOS takes the permission away at every update of the launcher. Before you uninstall the launcher, run the same command with `remove`.

## Making it the home screen

On the TV: Settings → Home screen → **How the launcher opens**. Choose a way, press OK and confirm. The launcher does the rest: it switches the old way off first, and puts it back if the new one does not work. No SSH needed. All the ways except *Off* need root.

| | Home app | Swap | Helper | Off |
| --- | --- | --- | --- | --- |
| **webOS** | 4.5, 5, 25, 26 | 6, 22 to 26 | almost any | any |
| **Home button opens** | the launcher | the launcher | the launcher; LG Home can flash first | LG Home |
| **Switching the TV on opens** | the launcher (on 4.5 and 5: as before) | what was on before | what was on before | as the TV is set |
| **LG Home** | keeps its tile | cannot be opened | keeps its tile | as usual |

**Which one to choose:** *Home app* if your TV offers it, otherwise *Swap*. *Helper* is for when neither works.

None of them changes LG's own files. Before you switch one on, read what it means for your TV:

### Home app

This is webOS's own choice of Home app, like the default browser on a computer. The launcher also tells the TV to open it when it is switched on and when the last app closes.

- **Restart the TV once after switching it on or off.** The TV reads its start-up rules only at a full start, so until then it opens what it opened before. The launcher offers the restart itself. Standby is not enough.
- **Before updating the TV's firmware, switch it *Off* and restart the TV.** An update can take root away. The TV would then keep the launcher's start-up rules with nothing left to remove them, and without SSH only a factory reset helps.
- After standby the launcher takes 2 to 3 seconds to open.
- After a firmware update that changes LG's start-up rules, LG Home can show first when the TV is switched on, until a new version of the launcher knows the new rules.
- On webOS 4.5 and 5 only the Home button changes. I have no such TV, so this is not tried on a real one.

### Swap

The TV still thinks it is opening LG Home, but finds the launcher in its place. The replacement is in memory only and is made again at every full start.

- After a full start LG Home can show for about 40 seconds before the launcher takes its place.
- On webOS 6, 22, 23 and 24 it is done differently: a small script stands in for LG Home's program and opens the launcher. When you switch it on, the launcher checks that the Home button really opens it, and puts LG Home back if not. I have no such TV, so please [report](https://github.com/fardroid/Simple-LG-launcher/issues) how it goes.

### Helper

A small script runs on the TV all the time and opens the launcher over LG Home whenever it comes up. It never covers an input or live TV.

### With Home Chooser

If you use [Home Chooser](https://github.com/webosbrew/home-chooser), choose the launcher there; there is nothing to set up here. While Home Chooser has a launcher chosen, the ways above cannot be switched on, because both would write the same settings of the TV.

### From SSH

If the launcher's screen does not open, the same can be done over SSH on the TV:

```bash
cd /media/developer/apps/usr/palm/applications/tld.my.simplelauncher/tools
sh homemode.sh status        # which way is on, and which ones this TV can use
sh homemode.sh set none      # LG Home back; or: default (Home app), mount (Swap)
```

What the scripts did is in `/tmp/launcher-homehook.log` and `/tmp/launcher-guard.log`.

## Uninstalling it

Use Settings → Home screen → **Uninstall the launcher**. It switches the way of opening off, uninstalls the launcher and deletes everything it put on the TV: its settings, the downloaded photos, and also your `calendar.txt`, `cals` and `wallpapers` in `/media/developer`. Copy those first if you want to keep them. If the TV has the launcher's start-up rules in memory, it restarts at the end.

*Reset the launcher*, in the same place, deletes the same things but leaves the launcher installed, as new.

**If you uninstall it in another way** (from the TV's app list or the Homebrew Channel), the TV could be left with a Home button that opens nothing. A small script, `guard.sh`, prevents that:

- **What it does.** It notices that the launcher is gone, gives the Home button back to LG Home, removes the launcher's start-up files and then itself. To be sure, it looks three times, 15 seconds apart, so an update is never taken for an uninstall.
- **When.** With *Home app* or *Swap* it starts within seconds, and with *Home app* the TV then restarts by itself if it needs to. In all other cases it runs at the TV's next full start.
- **Your data.** With *Delete the data when the launcher is uninstalled* on (it is at first), it deletes the same data as the button. Switch it off to keep your settings, calendar links and wallpapers.
- **If the TV shows "Content unavailable" when switched on,** the launcher was uninstalled while the script was not running. Wait: the script runs at this start, puts LG Home back and restarts the TV once.
- **By hand, over SSH:** `sh /media/developer/launcher-guard/guard.sh check` does the same check now. If the file is not there, the script has nothing left to do.

All this needs root. On a TV without it, an uninstall can leave the launcher's data folder behind.

## Calendars

In Google Calendar on a computer, open Settings, choose the calendar, and copy **Secret address in iCal format**. Any other calendar that gives an iCal link will do. Then add it in one of these ways:

- **From the phone** (the easiest): Settings → Home screen → *Set up from a phone*, and paste the link. The page also says where to find it in Google Calendar, Apple iCloud and Outlook.
- **With the remote:** Settings → Widgets → Calendars → *Add a link*.
- **From a computer:** put the links in a file, one per line, copy it to the TV, then choose *Read the list from a file* in Settings → Widgets → Calendars:

  ```bash
  ssh root@<tv-ip> 'cat > /media/developer/calendar.txt' < my-calendars.txt
  ```

A folder of `.ics` files (`/media/developer/cals/`) works as well.

The secret address gives read access to that calendar to anyone who has it. It is stored only on the TV and sent only to the calendar's own server. Don't commit it anywhere.

## Wallpapers

Settings → Wallpaper → Picture opens a gallery of the collection, USB drives and the TV's storage (`/media/developer`). OK ticks a picture, and the ticked ones make the slideshow, from any folders together. You can also send photos from the phone.

- **Your own pictures:** JPG or PNG, best at 1920×1080 to 3840×2160. The limits are 40 MB for a file, 120 megapixels for an ordinary JPG and 25 for a PNG or a progressive JPG. If a picture cannot be shown, the launcher says why.
- **The collection:** 84 photos of mountains, nature and space from Wikimedia Commons, and the thirteen abstract pictures of the [`wallpapers`](wallpapers) folder, drawn for this launcher and free to use. A picture downloads when you tick it and is deleted when you no longer use it. The authors and licences are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md#wallpaper-collection).
- **A new installation** starts with the mountains and downloads them in the background (about 30 MB). Untick them if you don't want them.

To copy a folder of pictures from a computer:

```bash
ssh root@<tv-ip> mkdir -p /media/developer/wallpapers
scp -O *.jpg root@<tv-ip>:/media/developer/wallpapers/
```

## Optional: a lighter TV

[tools/tv-tweaks.sh](tools/tv-tweaks.sh) stops LG Channels and the browser from loading in advance, so the TV has more free memory and unloads the launcher less often. It also turns off LG's promotions, sports alerts, recommendations and Live Plus (the TV recognising what is on screen). It is not part of the package: download the file, copy it to the TV and run it there:

```bash
scp -O tv-tweaks.sh root@<tv-ip>:/media/developer/
ssh root@<tv-ip> sh /media/developer/tv-tweaks.sh apply
```

It saves the old values first: `restore` in place of `apply` puts them back, and `status` shows what is set. Leave the file there: uninstalling the launcher with its data then puts LG's values back too.

## Privacy

There is no tracking of any kind. The TV contacts only these:

- **Open-Meteo:** the coordinates of your city, and what you type into the city search.
- **Your calendars' and feeds' own servers**, and the site of a website tile, for its icon.
- **Google News:** the country and the language you chose.
- **Wikiquote and Wikidata:** the language.
- **GitHub:** the check for new versions, and the wallpaper collection.

*Set up from a phone* is a page the TV serves on your home network (port 8788, plain HTTP), only while its screen is open on the TV. Anyone in the same network can open it then, so don't use it on a network you share with strangers. It shows your calendar links only in the copy of the settings you save.

## Credits

- [Hearth](https://github.com/rudra-avatar/Hearth) by rudra-avatar, which this is a fork of (and the idea for the pixel shift).
- [partridgeworks/webos-launcher](https://github.com/partridgeworks/webos-launcher), which Hearth itself grew out of.
- [Lumen](https://github.com/ammar027/lumen-webos), for the official way to be the TV's Home app.
- [Luma](https://github.com/ecklf/lg-luma) and [Glasshouse](https://github.com/rorygallagher2024/glasshouse), for the way to take LG Home's place, and Luma for the start-up picture.
- [Home Chooser](https://github.com/webosbrew/home-chooser) by webosbrew and [Homebar](https://github.com/rawinek/webos-homebar) by rawinek, for the Swap on webOS 6 to 24, and Home Chooser for the Home app way on webOS 4.5 and 5.
- [webos-debloat](https://gist.github.com/lucataco/7c303b443934008a9031a55cfca552ec) by lucataco, for the TV tweaks.
- [SDL-webOS](https://github.com/webosbrew/SDL-webOS) and the [native toolchain](https://github.com/webosbrew/native-toolchain) by webosbrew, [nlohmann/json](https://github.com/nlohmann/json), [pugixml](https://pugixml.org) and [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Nayuki.
- [Open-Meteo](https://open-meteo.com) for the free weather, and the [webOS Homebrew](https://www.webosbrew.org/) project, without which none of this would run.

[CHANGELOG.md](CHANGELOG.md) lists what changed in each version. Fonts and other bundled material are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). MIT licence, see [LICENSE](LICENSE). Not affiliated with LG Electronics; "LG" and "webOS" are their trademarks.
