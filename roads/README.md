# Lisbon highway data

`lisbon_highways.geojson` is the OpenStreetMap main-highway extract loaded by
the Lisbon scene (`models/infrastructure/LisbonRoads`). It is a standard
GeoJSON FeatureCollection (`RFC 7946`, WGS84 / CRS84) of `LineString` features,
clipped to the 40 x 50 km scene crop.

## Provenance and licence

| Property | Value |
|---|---|
| Source | OpenStreetMap, queried through the Overpass API |
| Query | `way["highway"~"^(motorway\|trunk\|primary\|motorway_link\|trunk_link\|primary_link)$"](38.55,-9.35,38.90,-8.85)` with `out geom` |
| Query timestamp | recorded in the file as `query_timestamp` |
| Crop | UTM 29N easting 473600–513600, northing 4258000–4308000 |
| Licence | © OpenStreetMap contributors, ODbL 1.0 |
| Attribution | <https://www.openstreetmap.org/copyright> |

The extract is adapted from OpenStreetMap data: geometry is clipped to the
scene crop, coordinates are rounded to 6 decimals (~0.1 m) and the selected
OSM tags are copied into `properties`. The full OSM JSON is not committed;
regenerate it with the script below.

## Format

```json
{
  "type": "FeatureCollection",
  "name": "lisbon_highways",
  "source": "https://www.openstreetmap.org",
  "attribution": "(c) OpenStreetMap contributors, ODbL 1.0",
  "licence": "https://opendatacommons.org/licenses/odbl/1-0/",
  "query_timestamp": "2026-12-05T02:07:08Z",
  "crs": {"type": "name", "properties": {"name": "urn:ogc:def:crs:OGC:1.3:CRS84"}},
  "bbox": [-9.302634, 38.469928, -8.843116, 38.920805],
  "features": [
    {
      "type": "Feature",
      "id": 4246626,
      "properties": {
        "osm_id": 4246626,
        "highway": "motorway",
        "name": "Autoestrada do Norte",
        "ref": "A1",
        "lanes": "3",
        "oneway": "yes",
        "maxspeed": "120",
        "surface": "asphalt"
      },
      "geometry": {"type": "LineString", "coordinates": [[-9.14, 38.70], ...]}
    }
  ]
}
```

`id`/`osm_id` are the OSM way ids; `highway`, `lanes`, `bridge`, `tunnel`,
`oneway`, `layer`, `maxspeed`, `surface`, `width`, `name` and `ref` are copied
verbatim when present. The runtime skips `bridge`/`tunnel` ways (see
[`docs/lisbon.md`](../docs/lisbon.md#roads)).

## Current extract

| Class | Ways | Stamped |
|---|---:|---:|
| motorway | 1,053 | 823 |
| trunk | 1,199 | 955 |
| primary | 5,021 | 4,617 |
| motorway_link | 918 | 794 |
| trunk_link | 930 | 808 |
| primary_link | 547 | 503 |
| **total** | **9,668** | **8,500** |

The Overpass bbox is the Lisbon metropolitan area (38.55–38.90 N,
9.35–8.85 W); ways outside the 40 x 50 km scene crop are clipped away, so the
southernmost edge of the crop has no downloaded roads.

60,576 source points; 44,301 stamped segments, 1,333.3 km of carriageway,
27.85 km² of corridor. 143 tunnel ways and 816 bridge ways are present in the
file but skipped by the loader.

## Regeneration

```sh
./scripts/fetch_lisbon_roads.py
# or keep the raw Overpass response for inspection:
./scripts/fetch_lisbon_roads.py --keep-raw /tmp/lisbon_osm.json
```

The script tries `overpass-api.de`, `overpass.kumi.systems` and
`overpass.private.coffee` in order, with one retry pass, then clips and
projects the ways. The output path defaults to
`roads/lisbon_highways.geojson`; the Makefile stages the whole `roads/` folder
to `bin/roads/` for the runtime application.
