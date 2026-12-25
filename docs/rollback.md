# Rolling back a release

How to take a bad release back on each channel, and what that does for a browser that already has it. The commands run on the build machine, on the main checkouts, where the packages, keys and publish settings are. Each block starts in the folder that holds them (`~/dev/superheavy`), and the ones that change folder do it in a subshell.

**A rollback stops new installs and updates. It doesn't fix a browser that already has the release:** no channel moves an installed browser to an older version by itself. Those browsers get well only from a newer release with the bad change reverted, so every rollback ends with one ("Then ship the fix").

Roll back when the release loses data, doesn't start or breaks a main path. For less, only ship the fix. When the release brought a new Chromium version, taking it back also takes back its security fixes, and the fix has to keep that version ("Then ship the fix"), so prefer the fix unless the release is unusable.

## Before you start

1. Check that no release run is going: `gh run list -R zakius/<repo> --workflow release.yml -L 3`. Cancel a run that would publish the same change (`gh run cancel <id> -R zakius/<repo>`).
2. Pause the nightly's rounds: `dubna/tools/rounds.py pause "rolling back <tag>"`. An open chain still ends with a release of main when main is past the last one, so merge the revert ("Then ship the fix") before that. The pause doesn't stop an update either: the daily chain and the hourly security check release main with a new Chromium by themselves. While the bad change is on main, keep them from it too: turn off the router's task in T3 and stop the hourly check (`systemctl --user stop dubna-security-watch.timer`), and turn both on again after the revert.
3. Don't rerun the bad release's own run afterwards: it would publish the release again.
4. Set the two versions, as their GitHub releases name them without the `v`:
   ```sh
   BAD=159.0.8154.112-1.20261224164534    # tennessine: 159.0.8154.112-1000515402
   GOOD=159.0.8154.112-1.20261223231258   # the last good one
   ```

## GitHub release

Keep the release and its `v` tag. The next release's notes start from the newest `v` tag (`tools/release_notes.py`), and the nightly takes a main whose tip has no `v` tag for unreleased and would release it again.

```sh
gh release view "v$BAD" -R zakius/<repo> --json body -q .body > /tmp/notes.md
sed -i "1i **Withdrawn:** <what is wrong>. Use v$GOOD.\n" /tmp/notes.md
gh release edit "v$BAD" -R zakius/<repo> --prerelease --notes-file /tmp/notes.md
gh release edit "v$GOOD" -R zakius/<repo> --latest
```

The packages stay downloadable, and the package repositories still send a machine with older metadata to them. If nobody may install them any more (lost data, a security hole), delete them from the release too, after the channels below are rolled back: `gh release delete-asset "v$BAD" <file> -R zakius/<repo> --yes`. A machine with older apt or dnf metadata then gets a 404 until it refreshes. The F-Droid server keeps its own copy of the APK, and so may Cloudflare, so clear both ("F-Droid").

## apt and dnf

`linux/publish-repo.sh` publishes the version folders in oganesson's `work/dl`, so move the bad one out of its sight and publish again:

```sh
(cd oganesson
mv "work/dl/$BAD" "work/dl/withdrawn-$BAD" &&
ln -sfn "$GOOD" work/dl/latest &&          # the site's build reads the package there
linux/publish-repo.sh)
```

`work/dl` holds the newest 3. If the last good release isn't among them, fetch it first, and withdraw every folder newer than it:

```sh
gh release download "v$GOOD" -R zakius/oganesson -D "oganesson/work/dl/$GOOD" -p '*.deb' -p '*.rpm'
```

dnf reads the new metadata within an hour, and apt at its next `apt update`. Machines that have the bad release keep it. Their user can go back by hand:

```sh
sudo dnf distro-sync --refresh oganesson
sudo apt update && sudo apt install --allow-downgrades oganesson=<GOOD>
```

## Windows

```sh
(cd oganesson
mv "work/dl/windows/$BAD" "work/dl/windows/withdrawn-$BAD" &&
windows/publish.sh "work/dl/windows/$GOOD")
```

A release can lack Windows packages, when its Windows build failed. If the bad one does, skip this section. If the good one does, take the newest good release that has them.

This points the site's download links, `SHA256SUMS` and the update feed (`/windows/appcast.xml`) at the good release. If its folder is gone, download its three Windows files into `oganesson/work/dl/windows/$GOOD` first, as for Linux (`-p '*windows*'`).

Which browsers have the bad release depends on its Chromium version, the only version the updater compares:

- **The same Chromium version as the release before it:** no installed browser updated to it, only new installs have it.
- **A newer Chromium version:** installed browsers updated to it within hours, and the updater ignores the older version in the feed.

In both cases a fixed build on the same Chromium version doesn't reach them by itself. They get the fix with the next Chromium version, or when the user runs the fixed release's installer, which installs over the same version. The installer refuses to go to an older Chromium version, so going back means uninstalling first, with "Also delete your browsing data" left off.

## F-Droid

`tennessine.py publish` indexes the APKs in `~/.local/share/tennessine-fdroid/repo`. Move the bad one out and publish the last good one, which is there already:

```sh
(cd tennessine
repo=~/.local/share/tennessine-fdroid/repo
mkdir -p work/withdrawn &&
mv "$repo/io.github.zakius.tennessine_${BAD##*-}.apk" work/withdrawn/ &&
./tennessine.py publish "$repo/io.github.zakius.tennessine_${GOOD##*-}.apk")
```

Move out every APK newer than the last good one. If the last good one is in `archive/` instead, move it to `repo/` first: `publish` empties `archive/`. If it is in neither, download it from its GitHub release and give `publish` that file.

A phone with the older index can still download the bad APK, from the server's cache even when GitHub no longer has it. To stop that, delete the APK from the GitHub release first, then clear the server's cache and Cloudflare's:

```sh
(cd tennessine && python3 - "io.github.zakius.tennessine_${BAD##*-}.apk" <<'PY'
import sys
import tennessine as t
host, path = t.env('FDROID_TARGET').split(':', 1)
t.run('ssh', host, f"cd {path} && docker compose exec -T fdroid sh -c 'rm -rf /var/cache/nginx/apk/*'")
t.run('ssh', host, 'python3', '-', t.env('CLOUDFLARE_TOKEN_FILE'), 'zakius.xyz',
      f'{t.FDROID_URL}/repo/{sys.argv[1]}', input=t.PURGE_SCRIPT, text=True)
PY
)
```

F-Droid and Obtainium then offer the good release to new installs. Android refuses to install an older version over a newer one, and uninstalling deletes the browser's data, so tell users who have the bad release to wait for the fix.

## The site

The install page shows the newest package on this machine and the releases page shows GitHub's notes, so publish the site again after the channels: `gh workflow run site.yml -R zakius/dubna --ref main`.

## Then ship the fix

1. Revert the bad change on main through a pull request, in every repo it touched. A change in dubna also needs each browser's `dubna` submodule moved.
2. Release with a `release-*` tag (README, "Releases"). On F-Droid the version comes from the commit's time, so the fix always counts as newer. On apt and dnf the Chromium version counts first, then the commit's time. So when the bad change is a Chromium update, don't revert to the older Chromium: machines with the bad release would never get the fix. Keep the version and fix what broke, or go to a newer one. On Windows the fix reaches installed browsers only as described above.
3. Resume the rounds: `dubna/tools/rounds.py resume`.
4. Delete the withdrawn packages once the fix is out: `work/dl/withdrawn-*`, `work/dl/windows/withdrawn-*` and tennessine's `work/withdrawn`.
