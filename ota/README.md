Signed latest.json and versions.json are generated only by the release workflow. Do not edit manually. Catalog lists the latest 20 compatible signed releases, with a signed SHA-256 and size for each firmware.bin. A verified 404 before the first publication is normal.

v1.0 archive omits signed indexes. Preserve existing production catalogs. Release publication is triggered by an explicit version tag; legacy 0.x clients require a USB or bridge upgrade before 1.x publication.

`animations.json` is a separate generated ECDSA-signed Lua catalog, published by `animations.yml` when Lua sources on main change. It references immutable Git commit assets and uses its own monotonically increasing revision and Engine API 4 (the new firmware also accepts signed API 2 and 3 catalogs). Do not edit or delete existing signed catalogs when applying a source ZIP.
