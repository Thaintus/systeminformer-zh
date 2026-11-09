# Process grouping sort regression

Run from a Visual Studio developer shell:

```powershell
python tools/tests/process-group-sort/run.py
```

Or pass `--vcvars C:/path/to/VC/Auxiliary/Build/vcvarsall.bat` and optionally
`--arch x86`. Outputs are created in a dedicated temporary directory.

The runner extracts the current production group value/total/display comparison
functions, private group index rebuild/lookup, native PID/priority/session/time comparators, sort macros, shared
comparator table and null-string/sort-direction helpers. The fixture provides
synthetic process types, simple-hashtable storage and string comparison endpoints. It
does not copy an alternate implementation of the comparator under test.

Cases cover ascending/descending numeric delegation, signed pseudo PIDs,
aggregate values, null/case-equivalent shared text, mixed group/real rows,
self-comparison, antisymmetry, transitivity and qsort from multiple permutations.
They run with all sequence IDs present, one sequence ID missing, and all IDs
missing to exercise native tie-breaking without changing the comparison rule
between different pairs of rows.
The runner also checks header/table size, macro lifetime and shared table usage.
The source SHA-256 identifies the captured functions for each invocation.

No System Informer process is launched. This verifies the comparison contract,
not live provider refresh, TreeNew painting or actual process actions.
