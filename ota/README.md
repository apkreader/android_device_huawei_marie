# OTA updates

The built-in Updater reads `ota/marie.json` on the `lineage-24.0` branch.
Sideload the first feed-enabled build once on devices running an older release.

To publish an update, sign a full OTA with the existing apkreader release keys
and upload the final ZIP as a release asset in this repository. From the device
tree, generate the feed using the uploaded filename and release tag, then commit
and push `ota/marie.json` after the asset is publicly downloadable.

```sh
python3 ota/generate-feed.py "$SIGNED_OTA_ZIP" "$RELEASE_TAG" --output ota/marie.json
```
