# Fold7 performance fixture

The company handoff includes a diagnostic Pocket XR CV10 APK with a reproducible single-window workspace. The app window is the Bilibili home activity at 420×747 dp (27°×48° in the workspace). The fixture does not save layout changes. Install Bilibili separately and confirm that its own layer draws before recording results.

To rebuild the fixture, use commit d6ac61e and apply the patch from this directory in a disposable checkout:

```shell
git apply docs/fixtures/fold7-bilibili-portrait.patch
gradle -Ppocketxr.cv10=true :app:assembleRelease
```

In the matched handoff runs Monado negotiated the 3200×2880 atlas, with 1600² context and 1280² inset per eye. The patch also accepts 1280² context for explicit comparison runs. The dimensions in the atlas startup log identify the actual configuration. The ordinary CV10 build uses the saved workspace. For a local test with no Bilibili, place a single Clock or other already-installed app window and keep it identical across arms. Record it as a separate scene.
