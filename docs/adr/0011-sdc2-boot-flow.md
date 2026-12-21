# SDC2 boot and update flow (as observed)

Companion to [ADR-0011](0011-sdc2-stock-slot-and-fs.md). Every arrow below is something a device did, with the count; nothing is
inferred. Red boxes are dead ends: no network request or power cycle leaves them, only a serial cable does.

```mermaid
flowchart TD
  P([power on / restart]) --> O{otadata points at}
  O -->|kit slot| K1[kit firmware boots<br/>first: otadata -> other slot]
  O -->|seller slot| S{how did the seller start,<br/>and is its volume untouched?}

  K1 --> K2{healthy for 180 s?}
  K2 -->|yes| KEPT[kept: otadata -> kit slot<br/>power cuts are now safe]
  K2 -->|power cut or hang within 180 s| O

  S -->|power-on, volume untouched<br/>4 of 4 OK| SOK[seller joins Wi-Fi]
  S -->|software restart from kit<br/>2 of 2 stuck| SST[seller shows setup QR, no network]
  SST -->|power cycle<br/>2 of 2 recovered| S
  S -->|volume formatted or written by kit<br/>2 of 2| DEAD[seller: 1970 date, no clock font,<br/>never joins Wi-Fi]:::dead
  DEAD -->|power cycle: seller again| DEAD

  SOK -->|/update_ota: writes the other slot,<br/>software restart; kit joined Wi-Fi 3 of 4,<br/>once only after a power cycle| K1
  KEPT -->|old kit ccb18c5: POST /api/stock<br/>soft restart into seller| S
  KEPT -->|new kit 35faf9f: POST /update<br/>writes the other slot, restart| K1

  classDef dead fill:#fdd,stroke:#c00
```

What the chart says before any device step:

- A kit firmware older than 35faf9f, whose volume is already `shared`, has **no safe way forward**. Its only exit to the seller ends in the
  dead box. It must stay where it is, and a power cut within 180 s of its boot sends it there too.
- The seller is only a safe step while its volume is untouched (`/api/diag` `"fs":"stock"`).
- The cause of the dead box is not known. The seller's LittleFS accepts on-disk version 2.1 (its `lfs_mount` compares against
  `0x20001`), so the version bump the kit's writes cause is not it.
