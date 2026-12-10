# OTA updates

The ROM sets `lineage.updater.uri` so the built-in Updater reads `ota/marie.json`
from this repository's default branch. Keep `lineage-24.0` as the default branch
for this feed. Sideload the first build with this property if Updater is still
using the official LineageOS server.

To publish an update, sign a full OTA with the existing apkreader release keys
and upload the final ZIP as a release asset in this repository. From the device
tree, generate the feed using the uploaded filename and release tag, then commit
and push `ota/marie.json` after the asset is publicly downloadable.

```sh
python3 ota/generate-feed.py "$SIGNED_OTA_ZIP" "$RELEASE_TAG" --output ota/marie.json
```
