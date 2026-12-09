# Save container size contract

A plain ASAV container stores total packed and expanded sizes at header offsets
`0x18` and `0x1c`. Its separate metadata blob repeats these totals at `0x1c` and
`0x20`; these values include the ASAV header. The metadata also stores its blob
length at `0x04`. All three size locations must agree after rebuilding a body.

The importer previously updated the data header, length and checksums while
retaining the template's two metadata size mirrors. That could pass the Python
round trip because the reader did not compare the mirrors. The native loader
uses the metadata bounds for decompression; a smaller replacement could cause it
to read beyond the actual input allocation. A private crash dump and the original
binary correlated this exact failure with stale template sizes. This finding does
not establish a general save-schema or game-version compatibility guarantee.

The writer now updates both mirrors before hashing metadata. The normal reader
and plain-container import inspection reject mismatched mirrors, including when
the remaining checksums are valid. Decoded JSAV input still requires a qualified
local plain-container template; inspection alone does not authorize live loading.

Synthetic tests cover changes to both packed and expanded lengths, stale mirrors
with valid checksums, exact unchanged-template rebuilding and import/install
round trips. Private checks additionally verify the original known-good template
is read unchanged and that the broken imported container is rejected. Actual
runtime reload is a separate acceptance requirement. No saves or crash dumps are
stored in source control.
