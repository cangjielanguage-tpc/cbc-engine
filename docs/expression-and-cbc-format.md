# Expressions and semantic CBC

## Values

Everything is a value: a byte string, a 64-bit integer, a floating-point value,
or an ordered list of values. Values can be compared by the `eq` relation:
same kind and contents; lists compare element by element. Floating-point values
compare by their bit representation, preserving signed zero and NaN payloads.
Strings compare byte for byte, not by text normalization.

Symbols, enum alternatives, property names and labels are ordinary strings.
There are no separate object, symbol, boolean or null expression kinds.
An empty list, an empty string, integer zero and the string `"none"` are distinct.

## Expression serialization (EFMT)

EFMT stores a table of values and identifies one as its root. This section is
sufficient to write an expression serializer without knowing the CBC schema.

**Scalar representation:** all integer fields have fixed widths, with no
variable-length encoding. The existing format uses the producer's native byte
order and floating-point representation, without recording either in the file.
For compatibility with the current little-endian targets, use little-endian
integers and IEEE-754 binary64 floats.

| File field, in order | Representation |
| --- | --- |
| Magic | Exactly 8 ASCII bytes: `EFMT:CBC`, without a terminator |
| Root | Unsigned 32-bit value-table index |
| Value count `N` | Unsigned 32-bit integer |
| Offsets | `N` unsigned 32-bit offsets, indexed by value ID |
| Payload | Encoded value entries |

Offsets are measured from the beginning of the payload, **not the file**.
Value IDs range from `0` through `N - 1`. Each entry starts with a one-byte tag:

| Tag | Kind | Remaining entry bytes |
| --- | --- | --- |
| `1` | String | Unsigned 32-bit byte count, followed by those bytes |
| `2` | Integer | Exactly 8 bytes containing the integer's 64-bit pattern |
| `3` | Float | One binary64 value on the targets described above |
| `4` | List | Unsigned 32-bit element count, followed by that many unsigned 32-bit value IDs |

Strings have no terminator and can contain arbitrary bytes, including NUL.
Signed integers use two's-complement bit patterns; signedness comes from context,
not an additional tag. Lists contain references, not inline values. Empty lists,
repeated references and both forward and backward references are permitted;
cycles are not. Value IDs and their numbering have no meaning outside the file.

To serialize: assign IDs to the values, encode each entry, accumulate its
payload-relative offset, then write the header, offset table and payload.
Packing entries consecutively in ID order requires no padding or alignment.
For example, values `0 = "x"`, `1 = 42`, `2 = [0, 1]` have entry sizes
`6`, `9`, `13`, offsets `[0, 6, 15]`, and root ID `2`.

Require a valid root and child IDs, recognized tags, in-bounds lengths and
offsets, and an acyclic value graph. Check all size arithmetic for overflow.
The current reader accepts at most 4,194,304 values; total file size and offsets
must fit unsigned 32-bit fields. There is no separate EFMT version field.

## CBC as values

The CBC semantic model adds conventions and a schema, not new expression kinds.
A structured object is a list of properties; each property is a two-element
list `[name, value]`. Names use the `prop.` prefix. The required `prop.etag`
property identifies the object's semantic kind, such as `"cbc.file"`,
`"type.def"`, `"method.def"`, `"type.sig"` or `"method.code"`.

For example, a type signature is represented as:

```text
[
  ["prop.etag", "type.sig"],
  ["prop.type", "TYPE_I32"],
  ["prop.type.args", []]
]
```

Property lookup is by name, not position. A schema specifies required and
optional properties, their kinds and valid combinations; duplicate property
names are invalid. Sequence-valued properties preserve element order.
A missing optional property and an explicitly present empty value are distinct.
The string `"none"` denotes absence only where the schema permits it.

Instructions are ordered lists beginning with an instruction-name string,
followed by operand values. Operands pair a kind-name string with a payload,
for example `["operand.ireg", 3]`. Enum alternatives and flags likewise use
explicit string names, rather than language-specific enum ordinals. Branches
and position metadata name symbolic labels rather than byte offsets.

EFMT serializes this semantic value model. It is **not executable CBC bytecode**.
Producing executable CBC additionally selects physical instructions, places
values, resolves references and labels, and encodes the target binary format.
Those decisions are not part of the semantic representation.

## Why this format

A small value vocabulary makes the container independent of CBC-specific tools.
Explicit string names keep semantic identities stable
when source enums are reordered or extended; schemas describe their meaning
without exposing enum numbering or memory layouts.

The model captures semantics, not instruction widths, pool positions, reference
numbers or packed fields. Consequently, readers can inspect and transform CBC
without reproducing its physical encoding choices, and different serializers
can produce different executable layouts from the same semantic input.
