<p align="center"><img src="assets/banner.png" alt="Parcel Blood: Code, Build, Ship, Manage."></p>

# Parcel Blood

Write it, merge it, ship it. One native home for your projects: the servers they run on, the places they deploy to, their git history and the coding agents that work in them, side by side.

This is [Parcel](https://github.com/parcelrs/parcel), first written in Rust, written again in [Blood](https://github.com/anomalyco/blood). It runs on Macs with Apple silicon.

<p align="center"><img src="assets/demo.png" alt="A project in Parcel Blood with an agent's conversation, its files and two changes to commit"></p>

<p align="center"><a href="https://youtu.be/x8RRyhP_i0Q"><img src="assets/film.png" width="640" alt="Watch the film on YouTube, 21 seconds"></a></p>

## Same app, new blood

Both apps on the same Mac, with the same data:

| | Rust | Blood |
| --- | ---: | ---: |
| Window on screen | 0.46 s | **0.23 s** |
| Terminal ready | 0.74 s | **0.21 s** |
| 40 MB printed in a terminal | 0.54 s | **0.50 s** |
| CPU while output streams | 33 % | **20 %** |
| Memory at rest | 123 MB | **97 MB** |
| CPU at rest | 1.1 % | **about 0.5 %** |
| App on disk | 64 MB | **11 MB** |

The two use different interface libraries, so not all of the difference is the language's.

## What it does

**Ship**
- **From change to production.** The card under Changes walks a branch forward: commit, push, pull request, checks, merge, deploy. Each step goes to an agent or to a dialog, as you choose.
- **Deploy & Build** finds what a folder can run and where it goes: Cloudflare, Vercel, Netlify, Firebase, Fly, Render, Heroku, Railway, Supabase, Convex, Docker Compose, and the tools of some twenty languages and frameworks.
- **SFTP, FTP, FTPS and WebDAV**: browse, edit, drag and drop, upload what changed. A password is kept only if you ask for it, in the macOS keychain.

**Review**
- **Changes** shows every changed file in one list, unified or side by side. **History** has a commit graph, and each project has its worktrees under it.
- **Second opinion**: what one agent just did goes to another to review, back and forth until they agree or need you.

**Agents**
- Claude Code, Codex, OpenCode, Copilot, Cursor and others in tabs that pick their conversation up where it was left, as a terminal or as a chat.
- What they cost, how much of each plan is left, and who is waiting for you.
- **They can read each other**, see below.
- A phone companion through a relay of your own, encrypted end to end.

**Around the work**
- Dev servers, watchers and checks in the menu bar, disk cleanup, notes and to-dos, and projects brought in from other editors.
- Rename or move a project's folder and it stays the same project, with its terminals.

And now and then a drop runs down from the window's top edge. macOS animates it, so it doesn't make the app redraw; Reduce Motion stops it.

## Install the beta

1. Download `Parcel-Blood-aarch64-apple-darwin.zip` from [Releases](https://github.com/parcelrs/parcel-blood/releases), unzip it and move **Parcel Blood.app** to your Applications folder.
2. Apple hasn't notarized it, so macOS stops the first launch. Open **System Settings › Privacy & Security**, scroll down to the message about Parcel Blood and press **Open Anyway**.

It needs a Mac with Apple silicon and macOS 15 or later. It installs beside Parcel and only reads its settings.

## Build it

You need a Mac with Apple silicon, the Xcode Command Line Tools and Blood 0.0.28.

```sh
blood toolchain install v0.0.28
./bundle.sh
open "Parcel Blood.app"
```

The tests:

```sh
~/.blood/toolchains/v0.0.28/blood test
```

## Try it

In any terminal of the app, `parcel` talks to the window around it:

```console
$ parcel ls
2 (you)  shell   idle     shop  Terminal
3        claude  working  shop  Upload resumes where it stopped

$ parcel read claude --reply     # the agent's last answer
$ parcel read 3 -n 80            # the last 80 lines of its screen
$ parcel open src/upload.rs      # opens the file in the window
```

## How it uses Blood

About 30,000 lines of Blood and a little C for what only macOS can do (the menu bar, the keychain, the falling drop).

- **`ui`** and **`ui.desktop`** draw the window; **`ui.terminal`**, **`vt`** and **`pty`** run the terminals; **`motion`**, **`image`** and **`svg`** do the rest.
- **Drawing is pure.** The model goes in and a view comes out; anything that touches the disk, a process or the network says so in its signature (`needs { std.sys.Fs }`), so tests run against a file system in memory.
- **Slow work never holds the window.** Git, servers and scans run in hidden commands that the loop reads as they answer.

A piece of it, the whole rule that keeps a shortcut from counting twice when it also has a line in the menu bar:

```blood
/// A line of the menu was chosen; false when its key was just taken.
pub fn Twice.menu(mut t: Twice, mods: u32, now: u64) -> bool {
    if t.key_ns > 0 && mods == t.key_mods && now.saturating_sub(t.key_ns) < PAIR_NS { t.key_ns = 0; return false }
    t.menu_ns = now
    t.menu_mods = mods
    true
}
```

| Folder | What is in it |
| --- | --- |
| `src/window` | the window: layout, input, frames, menus |
| `src/projects` | projects, workspaces, worktrees, notes |
| `src/terminal`, `src/files` | terminals and the `parcel` command; the editor and previews |
| `src/agents`, `src/usage` | agents, chats, second opinions; costs and limits |
| `src/git`, `src/build`, `src/servers` | git and GitHub; deploys and tests; servers and transfers |
| `src/system`, `src/phone`, `src/settings` | dev processes, disk, sleep; the phone; settings and updates |
| `native` | the C parts |

A file ending in `_view` draws, one ending in `_run` does the work behind it, and `_tests` stand beside what they test.

## Privacy

No telemetry and no account. It talks to your servers, to GitHub through your own `gh`, to the npm registry for news of the agents you have, to the signed list of releases, and to your relay if you set one up. What agents cost is read from the logs they keep on your computer.

## Credits

- [Blood](https://github.com/anomalyco/blood) and its packages
- [Lucide](https://lucide.dev) icons ([ISC](LICENSE-LUCIDE))
- [Symbol Icons](https://github.com/miguelsolorio/vscode-symbols) by Miguel Solorio ([MIT](symbols/LICENSE)), and logos from [Simple Icons](https://simpleicons.org) (CC0)
- Agent logos from [LobeHub icons](https://github.com/lobehub/lobe-icons) ([MIT](LICENSE-LOBEHUB)); the logos are trademarks of their owners and only name the tool
- [Anton](film/art/Anton-OFL.txt), the lettering of the banner (OFL)

## License

[MIT](LICENSE) © [Insya](https://insya.com)
