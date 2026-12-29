# Experimental SDK Improvements

Target SDK revision: 678f3ff

- callback-entries.patch: Supports verified secondary callable entries.
- gapfill-boundaries.patch: Prevents conflicting GapFill ownership.

Both patches passed independent and combined synthetic regression tests.

These are experimental SDK improvements, not production AC1-NX fixes.
The autosave/Continue callback crash remains unresolved.

GapFill testing against AC1 metadata removed 104 existing registrations.
Do not enable this patch in production without further validation.
