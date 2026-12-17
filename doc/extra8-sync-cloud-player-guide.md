# Sync Cloud — player guide

OpenStarbound can keep your saves in a normal folder that your cloud app already
syncs (Google Drive Desktop, OneDrive, Dropbox, a USB path, etc.). Turn it on in
**Options → Extras → Sync Cloud**.

**Always:** change the folder → press **Apply Sync Cloud (relaunch)** → **quit and
restart** the game. The new folder is live only after relaunch.

---

## 1. What Sync Cloud does

Sync Cloud remounts the game’s save root to an **OS folder** you choose.

- Pick the folder in Extras (type a path or use **Browse…**).
- Press **Apply Sync Cloud (relaunch)**.
- **Quit and restart.** Only then does that folder become the live save root.
- If the folder already contains OpenStarbound saves, the game can detect them
  after relaunch (Extras status line / boot log).

You do **not** need a Google or Microsoft account for the basic path. Desktop
Drive/OneDrive sync folders work as ordinary paths.

---

## 2. Quick path (no account)

1. Open **Options → Extras**.
2. Turn **Sync Cloud** **ON**.
3. Set a folder:
   - **Browse…** and choose a folder, **or**
   - type a full path into the text box.
4. Click **Apply Sync Cloud (relaunch)**.
5. If status says the folder is missing or not writable, fix the path and Apply
   again. Before Apply, Browse/path status may already say **existing save** or
   **new/empty folder** — you still must Apply and relaunch.
6. **Quit and relaunch** OpenStarbound.

After relaunch, play as usual. Your cloud desktop app syncs that folder like any
other files.

---

## 3. With Google Drive or OneDrive (optional Link)

Use this only if you want the game to **Link…** a user-visible cloud folder for
the active provider (in addition to the OS path from §2).

**Walkthrough:** Sync ON → Browse/type path → pick **one** provider → browser
sign-in → **Link…** → **Apply** → relaunch.

1. Sync Cloud **ON** with a folder path staged (§2).
2. Click **exactly one** mutex button: **Google Drive** *or* **OneDrive**
   (never both).
3. Complete browser sign-in when prompted. The game listens on local
   `127.0.0.1:8765` so the browser can return automatically; follow on-screen
   status. Do **not** share codes or tokens with anyone.
4. Click **Link…** so the game can find or create a **user-visible** folder
   (usually matching your path’s folder name, or `OpenStarboundStorage`).
5. Click **Apply Sync Cloud (relaunch)**, then **quit and relaunch**.

Signing in is optional for plain folder sync. Link stores non-secret folder
metadata only; your saves still live in the OS folder you chose.

---

## 4. H0 in one sentence

**Your saves stay in the OS folder you Browse’d; Link only stores non-secret
folder labels/ids so the game knows which cloud folder matches that path.**

The game does **not** silently switch to a hidden “app-only” vault as the
primary save root.

---

## 5. Apply guards (what the status line means)

| Situation | What happens |
| --- | --- |
| Sync Cloud ON but path **empty** | Apply **refuses** — set a folder first. |
| Folder **missing** or **not writable** (probe) | Apply **refuses** — create/fix the folder; sidecar is not updated with a bad path. |
| You change the path after **Link…** (stale link) | Prior cloud link is cleared — **re-Link**, then Apply. |
| **Browse…** or sign-in still open | Apply / Link stay disabled until that finishes (or you cancel). |
| Cancel Browse or cancel/fail sign-in | Previous path and the other provider stay as they were. |

Always read the short status text next to Apply after each step.

---

## 6. Conflict / integrity check (optional)

After Sync Cloud is ON, a provider is signed in, and **Link…** has staged a
remote folder, use **Checar sync…** in Extras:

1. The game downloads the cloud save into a **temporary** folder (not your live
   save path) and compares it to the local save.
2. If they match, status says they are aligned.
3. If they **differ**, you choose:
   - **Usar local** — your PC save overwrites the cloud (cannot undo automatically).
   - **Usar nuvem** — the cloud save overwrites the local folder (backup first if unsure).
   - **Ignorar nuvem por agora** — deletes the temp download, leaves local
     unchanged, and continues **exactly as before** this check (no cloud write).
4. The same check also tests whether the cloud save is readable. If it looks
   corrupt or incomplete, the game will **not** overwrite local without you
   confirming (Continuar com o local).

You do not need this button for ordinary play; it is there when you suspect two
machines diverged.

---

## 7. Sync OFF / sign-out

- Turn **Sync Cloud OFF**, then **Apply** and relaunch when you want the default
  storage location again.
- Unchecking the active **Google Drive** / **OneDrive** button signs out that
  provider for Sync Cloud (mutex peer stays clear).
- Sync OFF also **stops** Sync Cloud API calls and clears the active provider
  session from the Extras UI.

Canceling Browse or a failed Link does **not** by itself wipe the other vendor
or your staged path.

---

## 8. What not to do

- Do **not** expect the save folder to change **mid-session / mid-world** —
  always Apply + relaunch.
- Do **not** treat hidden AppFolder / app-data locations as the main save place;
  use a normal folder you can see in Explorer / Finder.
- Do **not** paste authorization codes, refresh tokens, or client IDs into chat,
  screenshots of secrets, or git.
- Do **not** enable both Drive and OneDrive at once — pick one (mutex).
- Do **not** skip Apply after Browse or Link — staging alone does not remount.

---

## 9. Where engineers dig

Technical sidecar keys, OAuth scopes, and implementation notes:
[`doc/extra8-cloud-save.md`](extra8-cloud-save.md).

Extras toggles table:
[`doc/extra7-settings-extras.md`](extra7-settings-extras.md).
