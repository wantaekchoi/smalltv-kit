"""Providers (docs/adr/0010-one-model-clean-architecture.md 2.5): each turns an upstream's bytes into model
observations. L3: no network, no files, no threads; relay.py fetches and hands the bytes over. PARSE is the one table
the relay dispatches on (a source's "type" in the area file)."""
from providers import gtfs, gtfs_rt, korail, kr_bus, readsb, readsb_file, seoul

PARSE = {
    "readsb": readsb.parse,
    "readsb-file": readsb_file.parse,
    "gtfs": gtfs.index,
    "gtfs-rt": gtfs_rt.parse,
    "seoul": seoul.parse,
    "korail": korail.records,
    "kr-bus": kr_bus.positions,
    "kr-bus-stop": kr_bus.arrivals,
}
