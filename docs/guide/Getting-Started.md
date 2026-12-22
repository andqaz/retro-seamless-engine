# From an installed game to a repeatable setup

Extract the full Windows package into a writable directory. Run RSE.exe. Keep the resources, modules, licenses and runtime files together. A packaged build includes its Windows App Runtime. Development tools are only needed to compile the source.

## Updating RSE

In **Settings → Updates**, leave automatic updates enabled for checks at startup and every six hours. RSE contacts GitHub over HTTPS without sending game profiles. A newer verified version is downloaded in the background. Close your game and exit RSE to apply it, or choose **Restart and update**. If you exit during a game session, check again after the game ends.

With automatic checks disabled, choose **Check for updates**, then **Download update** if a new version is available. A manually downloaded update will also install on exit. If a check fails, you can keep using RSE offline and try again later. Portable updates require a writable folder and do not register an installed application.

Users on 1.0.0 must update manually once. Close RSE and run Setup again, or extract the portable ZIP into the same folder without deleting user-data.

## Library

With game artwork enabled, RSE imports Steam covers, banners and icons in the background. It looks in the Steam cache first. For missing images, it requests artwork using the numeric AppID. Existing library entries are included. The files stay in `user-data/compat/artwork` for offline display. Some publishers supply only a horizontal image. Local games without a cover can use the Windows executable icon.

- **Steam** — select an installed title. RSE uses Steam to launch the registered game. Steam must be able to run it on its own.
- **Local** — press Ctrl+O and choose the game executable. Avoid selecting a shared folder or a setup utility. An adapter may need to prepare a copy of that directory.
- **Profile** — import a .rseprofile file and point it to your installation when prompted. Inspect the overwrite confirmation. No executable is supplied in a profile.

Use Ctrl+F to search. Enter selects the first match. Drag the library divider to resize it. Removing a library entry leaves the original installation in place.

## A useful starting point

Start with Original, native aspect ratio and the game’s usual frame cap. Save a well-lit view with a moving character. Try Balanced and compare the same view. Use High or Maximum only if fine textures remain stable in motion. Individual adjustments switch the selection to Custom. Check the active features line before launching again.

Geometry, engine settings and frame effects are independent. For an untouched reference, disable geometry and launch the original executable without the RSE adapter. A profile named Original alone does not undo changes you made in the game.

Steam descriptions depend on the languages supplied by the store. Local artwork can be attached to the profile. To change the launcher language, select it in Settings and restart RSE.
