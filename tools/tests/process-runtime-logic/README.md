# Process runtime regression

Run from a Visual Studio developer shell:

```powershell
python tools/tests/process-runtime-logic/run.py
```

Or pass `--vcvars C:/path/to/VC/Auxiliary/Build/vcvarsall.bat` and optionally
`--arch x86`. `--case graph`, `--case sid`, `--case history` and `--case cache`
select one family. `--source-root` selects a source tree with the same interfaces. All
generated C, objects and executables are kept in a dedicated temporary directory.

The cache case exercises the production TreeNew cell lookup, on-demand allocation,
bounded growth, allocation failure, invalidation and release.

The runner extracts current production graph allocation and draw guards, SID
cache globals, equality/hash, read, slow resolution, bulk insertion and flush
functions. It reports their SHA-256. GDI allocation/selection, LSA and cache
storage use mocks, while concurrent workers use real Windows threads and locks.

History cases cover shared zero samples, private writes, custom capacities,
buffer wraparound, allocation balance and the rolling CPU average.

Graph cases cover successful buffer reuse; DC, DIB, null bits and both bitmap
selection failure results; same-size recovery; zero/negative dimensions; and
balanced bitmap/DC ownership. The draw endpoint rejects stale or wrong-size bits.

SID cases cover misses, hits, LSA failures with null/empty/owned outputs, bulk duplicates, unresolved names,
caller references surviving flush, a deliberately paused reader blocking flush,
two simultaneous resolutions of one SID, and 9000 mixed operations across six
threads. Mock storage asserts that cache access holds the appropriate lock and
that LSA queries run without the cache lock. Reference and allocation counts
including the returned pointer array must return to zero after each case.

No application/plugin is built or launched and no real process action is used.
These checks establish local resource and concurrency contracts; they do not
replace GUI painting, live provider, Windows account lookup or device acceptance.
