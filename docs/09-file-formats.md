# 09 — File Formats

> Normative. Scope: the formats Aero Engine reads and writes on disk. Section 2 (scene v1) is
> enforced in code by `engine/reflect`'s scene_format layer (task 1.2.3); the doctest battery in
> `tests/scene_format_test.cpp` is its machine-checkable form.

## 1. Scope & policy

docs/04:51 — *"scene/asset formats may break without migration until v1.0; every format carries a
version field from day one (so post-1.0 migrations are possible without archaeology)."*

Every format defined in this document follows a two-layer strictness split:

| Key class | Policy | Rationale |
|---|---|---|
| Envelope structure (version, entities, id, name, parent, components shapes) | **REJECT**, fail-fast, one deterministic first error, no partial document | A structurally broken file has no meaningful partial load — which entities are even real? |
| Unknown envelope keys | **WARN + ignore** (the additive-evolution path) | Old readers keep loading newer, additively-extended files without a version bump |
| Component payload fields | The task-1.2.2 reader policy, applied at LOAD time: missing key silent, unknown key WARNed, present-but-bad WARNed + best-effort continue | Components evolve independently of the envelope; old scene files must keep loading after a component gains a field |
| Unresolvable component NAME (load time, task 1.4.2) | **WARN + skip** the component, continue the load | The same WARN-and-tolerate philosophy, one level up, applied to names the loader does not (yet) recognize |

**Canonical form.** UTF-8, no BOM, LF newlines, pretty 2-space indent, one trailing newline. Key
order and member-omission rules are per-format (section 2.4 for scenes). Numbers are canonicalized
per section 2.4; strings are escaped by `engine::JsonWriter`'s rules.

**The two round-trip guarantees**, which every format in this document satisfies:

1. Canonical text is **byte-stable** through parse → write: writing a document parsed from
   already-canonical text reproduces it byte-for-byte.
2. For **any** successfully-parsed text (canonical or not), writing is **idempotent**: write →
   parse → write reproduces the first write's bytes exactly.

Guarantee (2) is the one git-mergeable text actually needs day to day: a load → save cycle in the
editor is stable, so diffs stay meaningful and hand edits survive a round-trip.

## 2. Scene format v1

### 2.1 Envelope

| Key | Kind | Required | Range / rule | Default | Error on violation |
|---|---|---|---|---|---|
| `version` (root) | number, integral | yes | must equal `1` | — | missing / wrong kind / wrong value: see section 2.6 |
| `entities` (root) | array | yes | may be empty | — | missing / wrong kind: see section 2.6 |
| `id` (entity) | number, integral | yes | `1 <= id <= 2^64-1`, unique within the file | — | see section 2.6 |
| `name` (entity) | string | no | informational only, duplicates allowed | `""` (≡ absent) | wrong kind: see section 2.6 |
| `parent` (entity) | number, integral | no | must equal some `id` in the same file | `0` (≡ root, no parent) | wrong kind/value, unresolved, or cyclic: see section 2.6 |
| `components` (entity) | object | no | member keys are component type names, member values are payload objects | `{}` (≡ absent) | wrong kind, bad key, bad payload: see section 2.6 |

Unknown keys at root or entity level are **tolerated**: WARNed and ignored on load, and **stripped**
on the next canonical save (a load → save cycle loses them, with a load-time WARN naming each one).

One scene per file. Recommended extension `*.scene.json` — a convention only; loaders never sniff
file names or extensions. The editor's **Save Scene As** always writes a name ending in `.scene.json`
(the E.4.1 startup cascade finds scenes by that suffix, §4.10); Open Scene accepts any file.

### 2.2 Identity & hierarchy

Entity ids are `u64`, file-scoped, `>= 1`. **`0` is the reserved null/none sentinel** and is never a
valid id — it is the value `parent` takes by omission, never by being written explicitly as `0`.

`parent` references are **forward-reference legal**: an entity may name a parent that is declared
later in the `entities` array. Resolution happens after every id in the file is known. The parent
graph must be a **forest**: self-parenting and any cycle (of any length, including an entity hanging
off a cycle it is not itself part of) are hard errors.

Ids carry **no cross-file or session stability promise** in v1: they are not GUIDs and not runtime
handles. Task 1.4.2's loader maps `id -> live entity` in a load-time table and discards the table once
the scene is instantiated. Asset-grade, cross-file-stable identity is task 3.1.1's `.meta` GUID
system's job (section 5) — upgrading scene entity ids to something GUID-like, if that is ever needed,
is exactly the kind of breaking change the version field exists to gate.

The **save** direction (task 1.4.2's `saveWorld`) assigns file ids `1..N` in the `World`'s entity
iteration order. Entity `name`s **do** persist (task 2.2.1): the `World` stores an optional,
entity-level, purely informational name (`World::setName` / `World::name`) — entity-level exactly
like `parent`, and deliberately **not** a component, so the runtime model matches this document's.
A save emits `name` for every entity that has one and omits the key for every entity that does not,
since `""` ≡ absent (see the table above). Names are never validated, never made unique, and never
interpreted.

### 2.3 Components

The member **key** of a `"components"` object is the reflected type's fully-qualified C++ name,
exactly as `reflect-gen` registers it — the same string `--emit-meta` uses for `.type()` and the
generated `aeroReadJson` readers use in their own WARN messages.

The member **value** is the payload object `aeroWriteJson` emits for that component: one key per
supported field, in declaration order, with unsupported fields simply absent. This document defines
the payload shape **by reference** to the generated serializers (tasks 1.2.1/1.2.2) — it does not
restate field-level shapes. Field kinds reachable through the generated serializers are the
reflectable subset — JSON numbers for primitives, `{x,y,z}`/`{x,y,z,w}` for `Vec3`/`Quat`,
**from task 2.2.2 a JSON string for `std::string`**, escaped by the writer's rules with non-UTF-8
bytes passed through, and from task 3.1.5 a 32-hex-digit string for `engine::Guid` (lowercase on
write, any case on read, nil legal as 32 zeros — the component layer emits one key per supported
field unconditionally, so nil is this field's none state rather than an omission); purely additive
to scene v1 (envelope unchanged, every existing scene byte still reads and re-emits identically).
And from task E.2.1 the ninth built-in, `engine::Environment`, whose payload is eight keys in
declaration order — two `uint32` selectors, five `{x,y,z}` colours and one float — again purely
additive to scene v1, with no version bump (section 3).
And from task E.2.2 the tenth built-in, `engine::SpotLight`, whose payload is five keys in
declaration order — one `{x,y,z}` colour and four floats, the last two half-angles in radians —
again purely additive to scene v1, with no version bump (section 3).
And from task 4.4.1 the eleventh built-in, `engine::ScriptComponent`, whose payload is one key, `script`, a GUID
string — the script asset it runs, all zeros for none — again purely additive to scene v1, with no version bump
(section 3).
The field-level tolerance policy those generated readers apply, restated here for convenience:

| Field condition (at load) | Behavior |
|---|---|
| Key missing from the payload | Silent — the target field is left untouched (schema evolution) |
| Payload has an extra, unrecognized key | WARN, ignored |
| Key present but unreadable (wrong kind/shape) | WARN, that field left untouched, load continues with every other field applied |

Member order is preserved on load and re-emitted unchanged — this keeps hand-edit diffs minimal and
makes task 1.4.2's instantiation order deterministic (file order).

Duplicate component keys in raw text (the same type name appearing twice in one `"components"`
object) collapse **last-wins**, at the JSON layer, before the scene layer ever sees them — inherited
JSON-parser tolerance (documented, not a bug; the scene layer has no way to detect this after the
fact). A **hand-built DOM** (`parseScene(const JsonValue&)` on a root the JSON parser did not
produce) is the one place two members can still share a key — there `parseScene` rejects the
duplicate outright (section 2.6), so no path yields two records of one type on one entity.

### 2.4 Canonicalization notes

**Key order on save**, entity-level: `id`, then `name` **iff non-empty**, then `parent` **iff
non-zero**, then `components` **iff non-empty**. Root-level: `version`, then `entities`. Entities
within `"entities"` and components within a `"components"` object are emitted in **document order**
— the writer never sorts them.

**Numbers.** An integral-form lexeme (no `.`, `e`, or `E`) re-emits exactly, through the exact `i64`
or `u64` value it names; `-0` keeps its sign. Everything else re-emits as the shortest round-trip
double. Two documented lossy corners: an integral-form lexeme beyond the 64-bit range goes through
the double path (may lose precision), and a value that rounds to `+/-inf` (e.g. `1e999`) becomes
`null` — a later typed read then maps that `null` to NaN for a `float`/`double` field, so the chain
stays coherent end to end.

**Strings.** A `\uXXXX`-escaped input string normalizes to raw UTF-8 output on the first write.

### 2.5 Worked examples

Minimal (an empty scene):

```json
{
  "version": 1,
  "entities": []
}
```

Full (`engine::Transform` is now the real generated payload shape, task 1.3.2 — the example's bytes are
already correct; `engine::Camera`/`demo::Marker` stay illustrative until task 1.3.3; the envelope never
resolves any of them):

```json
{
  "version": 1,
  "entities": [
    {
      "id": 1,
      "name": "camera",
      "components": {
        "engine::Transform": {
          "position": {
            "x": 0,
            "y": 2.5,
            "z": -10
          },
          "rotation": {
            "x": 0,
            "y": 0,
            "z": 0,
            "w": 1
          }
        },
        "engine::Camera": {
          "fovDegrees": 60,
          "nearPlane": 0.1,
          "farPlane": 100
        }
      }
    },
    {
      "id": 2,
      "name": "crate",
      "components": {
        "engine::Transform": {
          "position": {
            "x": 0,
            "y": 0,
            "z": 0
          }
        }
      }
    },
    {
      "id": 3,
      "name": "lamp",
      "parent": 2,
      "components": {
        "demo::Marker": {}
      }
    },
    {
      "id": 4
    }
  ]
}
```

(Both examples end in one trailing newline in their canonical, on-disk form.) Entity 3 shows a
`parent` reference; entity 4 is a minimal, componentless entity; the `demo::Marker` payload shows a
tag component's empty-object form. Both examples are byte-pinned by `tests/scene_format_test.cpp`.

### 2.6 Error catalog

Checked in this order; the first violation wins (fail-fast, one error, no partial document). `line`/
`column`/`offset` are non-zero **only** for JSON-stage errors (malformed JSON text itself); every
scene-stage error carries zeros and puts its context (`entities[<i>]`, ids) directly in the message
text.

| Stage | Message |
|---|---|
| JSON | *(passed through verbatim from the JSON parser, with position)* |
| Envelope | `scene root must be a JSON object (found <kind>)` |
| Envelope | `missing required key "version"` |
| Envelope | `"version" must be an integer (found <kind-or-lexeme>)` |
| Envelope | `unsupported scene format version <N> (this build reads version 1)` |
| Envelope | `missing required key "entities"` |
| Envelope | `"entities" must be an array (found <kind>)` |
| Entity | `entities[<i>] must be an object (found <kind>)` |
| Entity | `entities[<i>]: missing required key "id"` |
| Entity | `entities[<i>]: "id" must be an integer >= 1 (found <kind-or-lexeme>)` |
| Entity | `entities[<i>]: duplicate entity id <id> (first used by entities[<j>])` |
| Entity | `entities[<i>] (id <id>): "name" must be a string (found <kind>)` |
| Entity | `entities[<i>] (id <id>): "parent" must be an integer >= 1 (found <kind-or-lexeme>)` |
| Entity | `entities[<i>] (id <id>): "components" must be an object (found <kind>)` |
| Component | `entities[<i>] (id <id>): component name must be a non-empty string` |
| Component | `entities[<i>] (id <id>): component "<type>" payload must be an object (found <kind>)` |
| Component | `entities[<i>] (id <id>): duplicate component type "<type>"` (see note) |
| Hierarchy | `entities[<i>] (id <id>): parent <p> does not reference any entity id in this scene` |
| Hierarchy | `entities[<i>] (id <id>): parent chain is cyclic` |

**Note (duplicate component type):** text input can never trip this line in `parseScene` — the JSON
object form of `"components"` already collapses a duplicate key (last-wins, section 2.3) before the
scene layer sees the document. It fires in exactly two places: `parseScene(const JsonValue&)` over a
**hand-built DOM** whose `"components"` object carries two members with the same key (the JSON
parser cannot produce that shape), and `validateScene` over a hand-built (not-yet-serialized)
`SceneDocument` — e.g. a future editor pre-save hook — whose `std::vector` carries two records of
one type. Both paths enforce the same ≤1-component-per-type invariant.

Success-only warnings (document order, `"scene: "`-prefixed):

| Warning |
|---|
| `scene: ignoring unknown key "<k>"` (root) |
| `scene: entities[<i>] (id <id>): ignoring unknown key "<k>"` (entity) |

### 2.7 Golden fixtures

Three scene files under `tests/fixtures/scenes/` are **content pins** for this format:

| File | Pins |
|---|---|
| `empty.scene.json` | the degenerate document — an empty `entities` array |
| `full.scene.json` | 8 entities, 16 components: all eleven built-in component types, a **forward** `parent` reference, a three-level chain, an entity with no `name` key, an entity with no `components` key, and two entities sharing one name |
| `edge.scene.json` | 4 entities, 3 components: the lexical corners — `-0`, two `null` payloads, both exponent signs, a full-precision decimal, all five string-escape classes, and 2-, 3- and 4-byte raw UTF-8 |

Each is an exact fixpoint of the writer — `saveWorldText(load(bytes)) == bytes`, and again on a
second cycle. **Nothing regenerates them.** There is no environment variable, CMake option, target or
script that can update one; a deliberate format change is a hand edit, reviewed in a diff, landed in
the same commit as the change to this document. The doctest batteries in
`tests/scene_serialize_test.cpp` (engine: text → `World` → text) and
`tests/editor/scene_golden_test.cpp` (editor: file → `World` → file, through the editor's own atomic
read/write pair) are their machine-checkable form, and they assert structure and semantics alongside
the bytes: bytes-in == bytes-out is necessary, never sufficient — a load/save pair that *both* stopped
handling a key would agree with itself.

**Non-finite floats, at the component layer.** §2.4 states the rule for JSON *lexemes*; this is its
typed consequence, and it is asymmetric. A `float` field holding NaN **or ±infinity** writes as
`null`, and reading `null` back yields **NaN**. So an infinity is lossy exactly once and byte-stable
from the first write onward, while a negative zero survives intact as the lexeme `-0`.
`edge.scene.json` pins all three cases end to end through a real component.

**String escaping, exhaustively.** A quote becomes `\"`, a backslash `\\`, a tab `\t`, a newline
`\n`; every other C0 control becomes `\uXXXX`. Multi-byte UTF-8 is emitted **raw**, never
re-escaped, and a `\uXXXX`-escaped input normalizes to raw UTF-8 on the first write (§2.4). Names are
never validated and never interpreted (§2.2), so a control character in a name is legal and
round-trips.

**Entity order is storage order, and a delete reorders the file.** §2.2 says a save assigns file ids
`1..N` in "the `World`'s entity iteration order". That order is the entity storage's **packed** order,
and destroying an entity is swap-and-pop: the last live entity moves into the destroyed entity's
slot. Consequently a save taken after deleting one entity **renumbers every later id and reorders the
entities**, and a `parent` reference that was forward can become backward. A one-entity edit
therefore produces a whole-file diff. This is the behaviour today and it is pinned by a test.
Stabilizing entity order across edits is a format-level decision — a stable sort key, a hierarchy
walk, or persistent per-entity ids — with a migration question attached and an interaction with the
`.meta` GUID system (§2.2, §5). **Answered inline rather than deferred further (task 3.1.1):** it
stays **unowned**. Phase 3's `AssetDatabase` (§5) gives *asset* files a stable cross-machine identity;
it does not touch scene entity ids, and this task deliberately does not adopt that open question just
because it landed in the same phase (2.2.5's lesson: do not attach an unrelated open item to a task
that already has its own full surface). It remains scoped for whoever picks it up next.

## 3. Versioning & evolution

The `"version"` key is validated **first**, before any structural check — so a future-format file
fails with `unsupported scene format version <N> (this build reads version 1)` rather than pages of
bogus structural complaints about a schema it never claimed to follow.

Additive optional keys at root or entity level do **not** bump the version — old readers WARN and
ignore them (the soft-forward path). Any breaking change (semantics, required keys, payload meaning)
bumps it.

Pre-1.0: the format may break freely with a version bump and **no migration** (docs/04:51).
Post-1.0: loaders migrate oldest → newest; the migration machinery itself is deferred until a v2
actually exists — building it speculatively, before there is a second version to migrate from, is
explicitly out of scope.

A load-then-save cycle **strips unknown keys** (with load-time WARNs naming each one) — acceptable
pre-1.0, and safely gated by the version check: a v2 file never successfully reaches a v1 save, since
it would have failed the version gate on load.

## 4. Project format v1

> Enforced in code by `editor/src/project.cpp` (the pure parse/write/validate half) and
> `editor/src/project_file.cpp` (the `<filesystem>`-and-SDL half); `tests/editor/project_test.cpp`
> (57 cases, task 2.6.1 plus its code-review round) is its machine-checkable form, including a
> three-fixture golden battery (§4.8) mirroring section 2.7's design.

### 4.1 Envelope

One `project.json` per project, at the project root. **Five root keys, in this exact order on
save**: `version`, `name`, `engineVersion`, `language`, `paths`; `paths` has exactly two members,
`assets` then `scenes`.

| Key | Kind | Required | Range / rule | Default | Error on violation |
|---|---|---|---|---|---|
| `version` (root) | number, integral | yes | must equal `1` | — | missing / wrong kind / wrong value: see §4.7 |
| `name` (root) | string | yes | validated by §4.3 | — | missing / wrong kind: see §4.7 |
| `engineVersion` (root) | string | yes | informational only, never compared for ordering, never a gate | — | missing / wrong kind: see §4.7 |
| `language` (root) | string | yes | `"ts"` or `"cpp"` | — | missing / wrong kind / unsupported value: see §4.7 |
| `paths` (root) | object | yes | exactly `assets` and `scenes`, both required | — | missing / wrong kind: see §4.7 |
| `paths.assets` (paths) | string | yes | a legal project-relative path (§4.4) | `"assets"` | missing / wrong kind / illegal: see §4.7 |
| `paths.scenes` (paths) | string | yes | a legal project-relative path (§4.4) | `"scenes"` | missing / wrong kind / illegal: see §4.7 |

`version` is validated **first**, before any other key — a file also missing `name` still reports the
version error, mirroring §2.6/§3's "first violation wins" and "future-format files fail fast" rules.

Unknown keys, at root or nested inside `paths`, are **tolerated**: WARNed (one WARN per key, by the
caller — this format's parser never logs, INV-P6) and collected in **true document order**. A nested
`paths.<unknown>` key is collected at the position `paths` itself occupies among the root members, not
after every root-level unknown regardless of where `paths` sits — one depth-first walk, not two
separate sweeps. Stripped on the next canonical save, exactly like §2.1's envelope-level unknowns.

### 4.2 Language

`ProjectLanguage` is `"ts"` (TypeScript) or `"cpp"` (C++), fixed at creation and never mixed
(ADR-008). New Project writes the language its dialog chose, `"ts"` preselected on every open (the choice is not
remembered), and the editor never writes the field again: `writeProjectText` has one caller, `createProject`, so a
language cannot change after creation. The field is read on every open; a hand edit takes effect on the next open. A
C++ project gates the editor (task 4.6.1): a `.ts` file is Text there rather than a Script asset, and Add Component
offers no component whose field names a Script asset. With no project open the editor behaves as TypeScript, and
nothing is hidden. Any other value is a hard reject, never a silent fallback.

### 4.3 Project name validation

Checked in this exact order, the first violation wins (mirrors §2.6's fail-fast discipline). This
table describes `validateProjectName`'s **actual behavior**, corrected from an earlier draft that
over-stated it in three rows (code-review round, task 2.6.1) — the code was already spec-correct
against D6 ("no trailing space and no trailing `.`"); only the doc was wrong:

| Order | Problem | Rule |
|---|---|---|
| 1 | Empty | zero bytes remain after **trimming** ASCII spaces/tabs from both ends of the name — this trim exists ONLY to decide this one rule; the untrimmed name is what every later rule (including 6) checks |
| 2 | TooLong | more than 64 UTF-8 bytes, measured on the **original, untrimmed** name |
| 3 | Separator | contains `/` or `\` anywhere in the original name |
| 4 | DotName | is exactly `.` or `..` |
| 5 | IllegalChar | contains any of `<>:"\|?*` or a C0 control byte. `/` and `\` are deliberately absent from this set — rule 3 (Separator) already catches both first, so this rule can never fire for either |
| 6 | TrailingSpaceOrDot | the **original, untrimmed** name ends with a space or a `.` — checked on `back()` only. **A leading space is legal and reaches no rule at all**: `" Foo"` is `Ok` and scaffolds a directory literally named `" Foo"`. This is deliberate, not an oversight — D6 only ever asked for a trailing check |
| 7 | ReservedDeviceName | is (ASCII-case-insensitively, stem before the first `.`) one of the 22 reserved DOS device names: `CON`, `PRN`, `AUX`, `NUL`, `COM1`–`COM9`, `LPT1`–`LPT9` |

All seven rules apply on **every** OS unconditionally — there is no `#if defined(_WIN32)` anywhere;
a name illegal on Windows is refused even when creating on macOS or Linux, so a project directory
never becomes unusable after being copied to a different platform.

### 4.4 Path fields

`paths.assets`/`paths.scenes` are checked with a **pure string** rule, deliberately never
`std::filesystem::path::is_absolute()` (`is_absolute("/shared")` is `false` on Windows — no root
name — so a POSIX-rooted value would sail through that check): non-empty, no leading `/`, no `\`
anywhere, no `:` anywhere (covers `C:` and `C:/x`), no `..` segment. A `.` segment is legal. Both
default to their own bare name (`"assets"`/`"scenes"`) when creating a new project.

### 4.5 Worked example

The exact bytes of `minimal.project.json` (152 bytes, one trailing newline, `tests/fixtures/projects/`)
— what `createProject`/New Project writes for a fresh TypeScript project:

```json
{
  "version": 1,
  "name": "MyGame",
  "engineVersion": "0.1.0",
  "language": "ts",
  "paths": {
    "assets": "assets",
    "scenes": "scenes"
  }
}
```

Byte-pinned by `tests/editor/project_test.cpp`'s golden battery (PG4, §4.8); regenerating it from a
build that silently changed the writer is exactly what that battery exists to catch.

### 4.6 Canonicalization notes

Same canonical-form policy as §1: UTF-8, no BOM, LF newlines, pretty 2-space indent, one trailing
newline. Key order is fixed (§4.1); members within `paths` are always `assets` then `scenes`, never
sorted or reordered by content. `New Project` writes exactly the same bytes `writeProjectText` would
produce from any other manifest carrying the same field values — there is no second code path.

### 4.7 Error catalog

| Stage | Message |
|---|---|
| JSON | *(passed through verbatim from the JSON parser, with position)* |
| Envelope | `project root must be a JSON object (found <kind>)` |
| Envelope | `missing required key "version"` |
| Envelope | `"version" must be an integer (found <kind-or-lexeme>)` |
| Envelope | `unsupported project format version <N> (this build reads version 1)` |
| Envelope | `missing required key "name"` |
| Envelope | `"name" must be a string (found <kind>)` |
| Envelope | `missing required key "engineVersion"` |
| Envelope | `"engineVersion" must be a string (found <kind>)` |
| Envelope | `missing required key "language"` |
| Envelope | `"language" must be a string (found <kind>)` |
| Envelope | `unsupported language "<value>" (expected "ts" or "cpp")` |
| Envelope | `missing required key "paths"` |
| Envelope | `"paths" must be an object (found <kind>)` |
| Paths | `missing required key "paths.assets"` / `"paths.scenes"` |
| Paths | `"paths.assets"/"paths.scenes" must be a string (found <kind>)` |
| Paths | `"paths.assets"/"paths.scenes" must be a non-empty relative path with no leading '/', no '\', no ':' and no ".." segment (found "<value>")` |

Success-only warnings (document order, caller-emitted — the parser itself never logs):

| Warning |
|---|
| `editor: project '<root>' -- ignoring unknown key "<k>"` |
| `editor: project '<root>' was created with engine version <manifest-version> (this build is <build-version>)` — D14: informational only, never a gate, and never emitted when the caller's own build-version string is empty (a test context, by convention) |

### 4.8 Golden fixtures

Three project files under `tests/fixtures/projects/` are **content pins** for this format, mirroring
§2.7's design exactly — no self-update flag, no environment variable, no target, no regeneration path
whatsoever:

| File | Pins |
|---|---|
| `minimal.project.json` | the exact bytes `createProject`/New Project writes for a fresh TypeScript project |
| `full.project.json` | nested `paths` content (`content/art`, `content/levels`), `language: "cpp"`, a non-ASCII name (`Café Rocket 🚀`) |
| `unknown-keys.project.json` | one root-level unknown key nested inside `paths` (`prefabs`) plus two root-level unknowns (`author`, `editorLayout`), pinning the document-order collection rule of §4.1 |

**Bytes are necessary and never sufficient — the same lesson §2.7 and task 2.5.2's S12 seed
established, re-proven for this format by sabotage seed S9 (task 2.6.1).** A `parseProject`/
`writeProjectText` pair that both stopped handling one key (`paths.scenes`) agreed with itself and
passed every byte comparison the moment the affected fixture was regenerated from the buggy build —
and stayed caught only by the semantic cases that read a fixture or a freshly-created project
directly (`PG5`–`PG7`), never by the cases that re-derive bytes and compare them. The battery
therefore always pairs byte-fixpoint cases with at least one semantic case that reads the fixture (or
a real `createProject` outcome) without re-deriving it — never bytes alone.

### 4.9 The recent-projects envelope

A small, separate versioned format at `recent_projects.json` (under `SDL_GetPrefPath`, not next to
the executable — it is *user* state that must survive rebuilding the editor into a fresh `build/`
directory, unlike `aero_editor.ini`): `{"version": 1, "projects": [<absolute path>, ...]}`. Same
canonical form as §4.6. Capped at 10 entries, newest-first, deduplicated on normalized bytes with no
case folding (two paths differing only in case get two rows — dedup is not the place to guess a
filesystem's case sensitivity). Never auto-pruned: a missing/renamed/unmounted target is left for
"Clear Recent Projects" to remove explicitly, since the destructive interpretation of a transient
`exists() == false` is the irreversible one. A corrupt, wrong-version or malformed file is tolerated —
one WARN, an empty list, the editor keeps running — with one exception: an individual non-string
array element is skipped and the rest of the list is kept, so one corrupt row never costs the whole
file. No golden fixtures; this format has no byte-stability requirement any caller depends on.

### 4.10 The per-project editor state envelope

**Nature.** Machine-local, per-project, derived, disposable. **One file per PROJECT**, at
`<projectRoot>/Library/editor-state.json` — beside `asset-cache.json` (§6), `BlenderExports/`
(§7.5) and the play recovery record and copy, `play-recovery.json` and `play-recovery.scene.json`
(§4.13), inside the directory that already carries a `.gitignore` containing `*`, is already excluded
from the asset scan by the project root's canonical path, and is already excluded from the file
watcher the same way. It records the editor's **working position** in that project, so that opening
the project resumes where you left it.

It is deliberately **not** in `editor_prefs.json` (§8.5): that file is one per MACHINE and its whole
nature is "a property of a person at a machine, not of a project", and a map keyed by project root
inside it would grow without bound, would have no eviction rule, and would break the moment the
project directory were renamed — which is exactly when a user most wants their scene back. It is
deliberately **not** in `project.json` (§4.1): that file is committed and shared, and a working
position is the worst possible thing to hand a teammate — §8.1 already makes this argument for the
Blender path.

The mirror-image weakness is intended, not a cost: copy the project to another machine and the
position does not travel. The position **is** machine-local, and `Library/` is where this document
already puts machine-local derived state.

**Envelope.** Two root keys, in this exact order on save.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1`; validated first |
| `lastScene` | string | no | a **project-relative**, `'/'`-separated path satisfying §4.4's relative-path rule, **or** empty. At most 1024 bytes. A non-string, an over-long value or an illegal relative path is a parse failure — never a coerced or truncated value |

**`lastScene` has THREE states, not two, and the third one is the point.**

| State | On disk | Means |
|---|---|---|
| **not recorded** | the key is absent, or the file is | nothing has ever been written here |
| **recorded empty** | `"lastScene": ""` | the user was on an **unsaved** scene when they left |
| **recorded** | `"lastScene": "scenes/level1.scene.json"` | the user was editing that file |

Collapsing the first two is the obvious simplification and it is wrong in a way a user notices
immediately: a person who chose `File ▸ New Scene` and quit would be handed somebody else's scene on
the next launch. The writer therefore **omits the key entirely** when nothing is recorded, and the
parser sets "recorded" from the key's **presence**. An **absent key is its own answer** and is not a
failure — which is what makes appending a key to this file a non-breaking change with no version
bump: the editor camera pose is the named candidate, and it lands here as one key.

An **unknown key** is ignored and the document still parses.

**Resolution.** On opening a project, the editor chooses a startup scene once, from four facts and
with **exactly one open attempt**:

| Situation | Result |
|---|---|
| recorded, and the file **exists** | open it |
| recorded, and the file is **missing** | the first `*.scene.json` directly under `paths.scenes`; if there is none, a new scene |
| recorded **empty** | a new scene, whatever `paths.scenes` contains |
| **not recorded** (no file, an unparseable one, or an absent key) | the first scene under `paths.scenes`; if there is none, a new scene |

The first-scene candidate is the first entry in the directory listing's own order that is **not a
directory** and whose leaf name ends in `.scene.json` (ASCII-case-folded, and something must precede
the suffix). The search is **non-recursive** — the top level of `paths.scenes` only — and hidden
entries are excluded.

**A recorded scene that EXISTS and fails to open STOPS there**: one error, the fresh default scene,
and **no second attempt**. Missing cascades; broken does not. Silently opening a *different* scene
than the one you last used is the same species of harm as silently opening a different project,
which §4.9's own startup rule already refuses.

A **missing** file is the default state, **silently** — the normal state on a machine that has never
opened this project. A file that **exists and cannot be read** (a directory, or one the OS refuses),
that does not parse, or that carries a wrong `version`, is the default state **plus one warning**,
emitted from the project-open path and nowhere else. The state is an **optimisation, never a gate**:
the project still opens.

**Identity vs content.** There is no identity here at all: the file is one remembered path. Losing it
costs one `File ▸ Open Scene`. It is written **only when the open scene changes inside one project**
— never per frame, and never on a tick that merely **read** it, which means opening a project writes
nothing at all. A **project change adopts the new pair silently**; only a scene change writes. A
**failed write is not retried**: the in-memory baseline advances anyway, so a read-only `Library/`
costs one warning per scene change rather than one per frame.

A **stale record is never auto-pruned.** A record naming a scene that has been deleted, renamed or
moved is left exactly as it is and re-resolved on the next open — §4.9's own rule, for the same
reason: the destructive interpretation of a transient `exists() == false` is the irreversible one. A
consequence worth stating rather than discovering: after a cascade, the record still names the
missing scene, and it is corrected only when the user next changes scene. The behaviour is right
every time, and if the missing scene comes back the record means exactly what it says.

A scene opened from **outside** the project root has no relative form and is recorded as `""` — a
forgotten position, never a path pointing out of the project it belongs to.

**Canonicalization.** `writeTextFileAtomic`, `JsonWriter`'s default configuration (pretty, 2-space),
fixed key order with `version` first, exactly one trailing `\n`; re-parses equal. Two writes of the
same value produce byte-identical files. The writer creates `Library/` when it is absent and writes
`Library/.gitignore` **only when absent**, never overwriting one, from the same constants §6 uses —
so a project can never acquire a committed `editor-state.json`, even on the first write into a
`Library/` the asset scan has not yet created. A `.gitignore` failure does not block the state write.

**This file is EDITOR-ONLY.** The runtime never reads it.

No golden fixtures; this format has no byte-stability requirement any caller depends on beyond the
canonical form above.

### 4.11 The project's script typing files (task 4.2.2)

A TypeScript project (`language` `ts`, §4.2) carries two files that let the project's editor type-check a script
against the engine's API. The editor writes both when it adopts a project, whether through Open Project or through
Create Project. A C++ project gets neither. Both writes sit beside `adoptProject`, never inside it, and each failed
file costs one `WARN` and nothing else: the project is open either way.

A TypeScript project's scripts are also transpiled into `Library/Scripts/` (§15), staged in `Library/ScriptStaging/`.

| File | Kind | Written | Committed |
|---|---|---|---|
| `<projectRoot>/tsconfig.json` | the project | only when nothing is at the path | yes, by whoever owns the project |
| `<projectRoot>/Library/types/aero-engine.d.ts` | derived | when its bytes differ from the build's copy | never |

**`tsconfig.json` is the project's own.** The editor creates it once, from `editor/templates/tsconfig.json.in`, and
never reads, merges or rewrites it afterwards. A file already at the path wins, and so does a directory wearing the
name. The template is strict JSON, one placeholder replaced by the JSON string `"<paths.assets>/**/*.ts"` (a trailing
`/` removed from the manifest's `paths.assets` first). What each setting is for:

| Setting | Value | Why |
|---|---|---|
| `target` | `ES2023` | The quickjs-ng the VM embeds compiles the regexp `v` flag and matches it wrongly (R25), and the TypeScript compiler refuses that flag below `ES2024` (TS1501). Raising it waits for a fixed backend. `tsc` does not emit here, and esbuild ignores the setting for syntax lowering, so R21's `using` constraint stays on the esbuild command line (4.3.1) |
| `lib` | `["ESNext"]` | Types `using` and `DisposableStack`, which the VM has. TypeScript 5.9.3 has no `es2025` lib |
| `types` | `[]` | No ambient package, so no Node or DOM global leaks into a script |
| `module`, `moduleResolution` | `ESNext`, `bundler` | The VM loads ES modules; extension-less relative imports are the bundler's resolution |
| `strict` | `true` | The shipped declarations are written for it (`T \| null` results) |
| `noEmit` | `true` | The compiler only checks; esbuild produces the JavaScript |
| `verbatimModuleSyntax` | `true` | Makes the compiler refuse a type-only import esbuild would keep as a runtime import (TS1484) and a type re-export it would emit (TS1205) |
| `files` | `["Library/types/aero-engine.d.ts"]` | Reaches the declarations although `exclude` drops `Library/` |
| `include` | `["<paths.assets>/**/*.ts"]` | The scripts |
| `exclude` | `["Library"]` | `paths.assets` may be `"."` (§4.4 accepts it), and then the include glob would reach `Library/Trash/` (§6.10), whose files are not scripts |

**`Library/types/aero-engine.d.ts` is derived.** It is the build's declarations: the hand-written prelude (`Vec3`,
`Quat` and `Entity` as the script runtime installs them) followed by one block per built-in component header, emitted
by `reflect-gen --emit-dts`. The editor embeds the text at build time and writes it through the atomic writer, after
creating `Library/` and, only when absent, its `.gitignore` (§4.10's rule). A file whose bytes already equal the
embedded text is not touched. `Library/` is `.gitignore`d, so a fresh clone has no declarations until the editor opens
the project once; a compiler run before that reports `engine` as an unknown namespace. Each editor build embeds its own
copy, and opening the project replaces a copy that differs.

**Known gaps** (the declarations describe what the VM installs, and the VM installs less than the library types):

- `Intl` is typed by `lib` `ESNext` but absent from the VM.
- `queueMicrotask`, `performance`, `atob` and `btoa` exist in the VM but carry no declaration, so the compiler refuses
  them (TS2304) although they run.

No golden fixtures: the declarations' text is pinned by the drift cases that compare it with a live VM and by the
`typescript.*` ctest cases that compile it, not by a stored copy.

### 4.12 The C++ project's files (task 4.5.2)

A C++ project (`language` `cpp`, §4.2) is given four files by `writeCppProject`, rendered from the project's name by
`renderCppProject` from `editor/templates/cpp-project/`. A TypeScript project is given none of them, and the C++ project
gets no `tsconfig.json` or declarations (§4.11).

| File | Kind | Written | Committed |
|---|---|---|---|
| `<projectRoot>/CMakeLists.txt` | the project | only when nothing is at the path | yes, by whoever owns the project |
| `<projectRoot>/src/main.cpp` | the project | only when nothing is at the path | yes, by whoever owns the project |
| `<projectRoot>/README.md` | the project | only when nothing is at the path | yes, by whoever owns the project |
| `<projectRoot>/.gitignore` | the project | only when nothing is at the path | yes, by whoever owns the project |

**The files are the project's own.** The writer never reads, merges or rewrites a file after creating it. A file already
at a path wins, and so does a directory wearing the name; a second run reports every file unchanged and leaves its bytes
and modification time alone. One file failing (a file named `src`, say) does not stop the others, and the writer removes
and renames nothing of its own. An empty project root fails every file and touches nothing. The folder the files land in
is made by the caller.

| File | Holds |
|---|---|
| `CMakeLists.txt` | `find_package(AeroEngine CONFIG REQUIRED)` and `aero_add_game(<identifier> src/main.cpp)` (docs/04, "The C++ SDK") |
| `src/main.cpp` | the hello-cube: a window, a lit cube that spins, a camera and a light; it includes `<aero/...>` and standard headers only |
| `README.md` | the build commands, the run line for each OS, the keys, and how a game registers its own components |
| `.gitignore` | the single line `build/` |

**Three tokens, one pass.** Each template holds `@AERO_PROJECT_ID@`, `@AERO_PROJECT_TITLE@` and `@AERO_PROJECT_NAME@`.

| Token | Replaced with | Reaches |
|---|---|---|
| `@AERO_PROJECT_ID@` | `game_` followed by the name with every byte outside `[A-Za-z0-9_]` replaced by `_` | CMake's project and target names, and the executable's name |
| `@AERO_PROJECT_TITLE@` | the name as a C string literal's body: `"` and `\` backslash-escaped, every byte under 0x20, 0x7F or over 0x7F as a backslash and exactly three octal digits | the string literal that is the window's title in `main.cpp` |
| `@AERO_PROJECT_NAME@` | the name, byte for byte | the README's heading |

The name passes the rules of §4.3, which still admit `test`, `all`, `CMAKE`, a leading digit and every non-ASCII byte,
and which admit `@`, `{` and `}`. The `game_` prefix closes the reserved CMake names and the leading-digit class at once,
so the identifier needs no table. The literal's escapes are always three digits, so a digit that follows an escaped byte
cannot join it, and every byte in the file stays 7-bit, so a compiler's code page cannot change a name. The render walks
each template once from the start and appends: replaced text is never rescanned, so a project named `@AERO_PROJECT_ID@`
keeps that text literally. The title reaches the window as data and never as a format string.

The writer's one product caller is New Project, for `"cpp"` (task 4.6.1): it runs once, when the project is created, and
never on a later open, so a `main.cpp` the developer deleted on purpose is not put back. A file it cannot write costs
one WARN, and the project opens anyway: the manifest is valid and nothing is rolled back. The test that builds and runs
a generated project (`sdk.template`) is the other caller.

### 4.13 The play recovery record (task 4.7.3)

> Enforced in code by `editor/src/play_recovery.cpp` (`parsePlayRecoveryState` / `writePlayRecoveryStateText` /
> `readPlayRecoveryState` / `writePlayRecoveryState` / `writePlayRecoveryCopy`); `tests/editor/play_recovery_test.cpp`
> is its machine-checkable form.

**Nature.** Machine-local, per-project, derived, never committed. Two files: the record,
`<projectRoot>/Library/play-recovery.json`, and the copy, `<projectRoot>/Library/play-recovery.scene.json`, beside
`editor-state.json` (§4.10) inside the directory that is `.gitignore`d and excluded from the asset scan and the file
watcher (§15.6). They are the editor's seatbelt around Play (R11): when the editor goes down while a game is playing a
scene with unsaved changes, the next open of the project offers the scene from before Play back.

**The copy** is scene format v1 (§2): the bytes Save Scene writes, `sceneToText` of the World about to be parked. Only
a Play from Edit of a scene with unsaved changes, titled or untitled, writes it, in a build with scene I/O. The scene's
own file is never written by Play.

**The record's envelope.** Four root keys, in this exact order on save. Every key is required: the record is written
whole by one writer, so a missing key means a damaged file, and a damaged record must never offer.

| Key | Kind | Required | Meaning |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1`; validated first |
| `playing` | bool | yes | a game was started and no Stop has written since |
| `scene` | string | yes | the scene the document was on at Play: a **project-relative**, `'/'`-separated path satisfying §4.4's relative-path rule, at most 1024 bytes, **or** empty (an untitled scene, or one outside the project). Written even when empty |
| `copyWritten` | bool | yes | that Play wrote the copy |

```json
{
  "version": 1,
  "playing": true,
  "scene": "scenes/main.scene.json",
  "copyWritten": true
}
```

**Parse refusals.** The record is damaged, never read as defaults, when the text is not JSON; the root is not an
object; `version` is missing or is anything but the number `1` (`2` and the string `"1"` included); `playing` or
`copyWritten` is missing or not a bool (`1` and `"true"` are refused); `scene` is missing or not a string; `scene` is
longer than 1024 bytes (a failure, never a truncation); or a non-empty `scene` is not a legal relative path (`/abs`,
`a/../b`, `a\b` and `C:/x` are refused). An **unknown key** is ignored and the record still parses.

**Writers.** Each write is one whole-file atomic rewrite; the record's other fields are kept wherever only `playing`
changes.

| When | What is written | A failed write |
|---|---|---|
| Play from Edit, the scene dirty, scene I/O available | the copy, then the record `{playing: true, scene, copyWritten: true}` | Play is refused: one ERROR names the file and the reason, the mode stays Edit and nothing is parked |
| Play from Edit, the scene clean | the record `{playing: true, scene, copyWritten: false}`; an existing copy keeps its bytes | one WARN; Play starts |
| Play from Edit, the scene dirty, no scene I/O (`AERO_REFLECT_TOOLS=OFF`) | one WARN that no copy is written, then the record `{playing: true, scene, copyWritten: false}` | one WARN; Play starts |
| every Stop (the toolbar, the chord, a request, a Quit while playing or paused) | the record with `playing: false`, its other fields as Play set them | one WARN |
| an answer to the offer, Recover or Discard | the record `{playing: false, scene, copyWritten: true}` | one WARN |

A resume from Pause writes nothing: only a control that takes the mode from Edit to Playing does. A Play refused because
a modal is up writes nothing either. Both writers create `Library/` when it is absent and write `Library/.gitignore`
**only when absent**, never overwriting one, from the constants §6 uses; a `.gitignore` failure does not block the
write. **Nothing deletes either file**: a finished Play's copy, or one Discard answered, stays until the next dirty Play
overwrites it, and `play_recovery.cpp` is in `check-project-no-delete.sh`'s Check A.

**The reader** is a project open (`openProjectPath`: at launch, from the Welcome window or recents, or through Open
Project), after the last-scene restore of §4.10. A missing record is the normal state, silently. A record that exists
and cannot be read (a directory, or one the OS refuses) or does not parse is one warning naming it and no offer, in
every build configuration. The offer is raised for exactly one combination: scene I/O available, the record read,
`playing` and `copyWritten` both true, and the copy present. A project New Project creates has no record and is never
read. **Recover** parses the copy first and swaps only on success: the copy becomes the current scene, bound to the
record's `scene` made absolute (no path for `""`), unsaved with an empty undo history. **Discard** keeps the scene the
open showed and the copy's bytes. A copy that is gone or does not parse is one error, and the open's scene stays; the
answer still finishes the record.

**Canonicalization.** `writeTextFileAtomic`, `JsonWriter`'s default configuration (pretty, 2-space), the fixed key
order above with `version` first, exactly one trailing `\n`; re-parses equal. Two writes of the same value produce
byte-identical files.

**These files are EDITOR-ONLY.** The runtime never reads them.

No golden fixtures; `RV1` pins the canonical text byte for byte.

## 5. Asset meta format v1

> Enforced in code by `editor/src/asset_meta.cpp` (the pure parse/write/lifecycle half) and
> `editor/src/asset_database.cpp` (the `<filesystem>`-and-disk half, task 3.1.1);
> `tests/editor/asset_meta_test.cpp` and `tests/editor/asset_database_test.cpp` are its
> machine-checkable form, including a three-fixture golden battery (§5.7, task 3.2.1's
> `importer-settings.meta` the third) mirroring §4.8's design.

### 5.1 Envelope

One `.meta` per source asset, named `<full source file name>.meta`, in the same directory. Up to three
root keys, in this exact order on save.

| Key | Kind | Required | Rule | Error |
|---|---|---|---|---|
| `version` | number, integral | yes | must equal `1` | §5.4 |
| `guid` | string | yes | exactly 32 hex digits, any case; must not be nil | §5.4 |
| `importer` | object | no | additive at v1, task 3.2.1 -- see §5.9 | §5.4 |

`version` is validated first. Unknown root keys are WARNed (by the caller) and ignored, collected in
document order.

### 5.2 Identity

The GUID is 128 random bits, minted once when the asset is first discovered and never changed. It is
**not** an RFC 4122 UUID and carries no version or variant bits. The all-zero value is the reserved
none sentinel and is never valid inside a `.meta`. Canonical text is 32 lowercase hex digits, high 64
bits first; readers accept any case, writers always emit lowercase.

### 5.3 Lifecycle

> A `.meta` is written in exactly two situations: when an asset has none, and when two assets claim
> one GUID. A valid `.meta` is never rewritten. An invalid one is never overwritten. A `.meta` whose
> asset is gone is never deleted. Identity is preserved across a move or rename by the sidecar
> travelling with the asset; an editor operation that moves an asset must move its sidecar in the same
> operation.

### 5.4 Error catalog

Mirrors §4.7's shape; JSON-stage errors pass through with position, every other stage carries zeros.

| Stage | Message |
|---|---|
| JSON | *(verbatim from the JSON parser, with position)* |
| Envelope | `asset meta root must be a JSON object (found <kind>)` |
| Envelope | `missing required key "version"` |
| Envelope | `"version" must be an integer (found <kind-or-lexeme>)` |
| Envelope | `unsupported asset meta format version <N> (this build reads version 1)` |
| Envelope | `missing required key "guid"` |
| Envelope | `"guid" must be a string (found <kind>)` |
| Envelope | `"guid" must be 32 hexadecimal digits (found "<value>")` |
| Envelope | `"guid" must not be the nil GUID` |

Success-only warnings (document order, caller-emitted; the parser never logs):

| Warning |
|---|
| `editor: asset meta '<relative path>' -- ignoring unknown key "<k>"` |

The same warning covers a `k` nested inside the `importer` block (§5.9): a key the parser did not
recognise there is reported with its DOTTED PATH, e.g. `"importer.foo"` or `"importer.settings.foo"`,
through this identical mechanism -- never a second warning shape.

**Importer-block messages (task 3.2.1, §5.9) — non-fatal, returned directly by `parseMeta`, never
touching `error`/`guid`/`unknownKeys` above.** First violation wins, in the order shown; a JSON kind is
`<kind>`, and a number that fails a *form* rule (non-integer, non-finite) instead shows its own
quoted lexeme, exactly like `<kind-or-lexeme>` above.

| Message |
|---|
| `"importer" must be a JSON object (found <kind>)` |
| `missing required key "importer.name"` |
| `"importer.name" must be a string (found <kind>)` |
| `missing required key "importer.version"` |
| `"importer.version" must be an integer (found <kind-or-lexeme>)` |
| `missing required key "importer.settings"` |
| `"importer.settings" must be a JSON object (found <kind>)` |
| `missing required key "importer.settings.scale"` |
| `"importer.settings.scale" must be a finite number (found <kind-or-lexeme>)` |
| `missing required key "importer.settings.importMaterials"` |
| `"importer.settings.importMaterials" must be a boolean (found <kind>)` |
| `missing required key "importer.settings.importAnimations"` |
| `"importer.settings.importAnimations" must be a boolean (found <kind>)` |
| `missing required key "importer.settings.importSkins"` |
| `"importer.settings.importSkins" must be a boolean (found <kind>)` |

### 5.5 Worked example

The exact **65 bytes** a creation writes:

```json
{
  "version": 1,
  "guid": "a3f1c07e5b8d42198e6f0c3d7a2b4b92"
}
```

### 5.6 Canonicalization

§1's policy, unchanged. Key order fixed, never sorted by content.

### 5.7 Golden fixtures

`tests/fixtures/assets/` — content pins with **no regeneration path whatsoever** (§2.7/§4.8's design,
third application), plus §4.8's standing warning restated: bytes are necessary and never sufficient,
so every byte-fixpoint case is paired with a semantic case that reads the fixture without re-deriving
it. `importer-settings.meta` (task 3.2.1) pins the §5.9 envelope with a **non-default** block, byte for
byte, alongside `minimal.meta` (the two-key envelope) and `unknown-keys.meta` (the unrecognised-key
case, whose own `importer` value is a bare string — MALFORMED, not a §5.9 block at all, so it stays an
ordinary unknown key exactly as it did before task 3.2.1).

### 5.8 Scope of v1

Directories carry no `.meta`. Content hashes and dependency records did NOT arrive here: task 3.1.2
put them in §6's machine-local import cache instead, and this prediction was wrong. A hash in a
committed file would need a third write path (repealing §5.3's never-rewrite rule), would dirty two
files on every save, and would put unresolvable merge conflicts on derived data. **Import settings
arrived at task 3.2.1**, as §5.9's additive, optional `importer` block — user intent, committed to git,
surviving a machine change, exactly as this section previously predicted; §6's `metaHash` already
invalidates an import when they change.

### 5.9 The optional `importer` block (task 3.2.1)

An OPTIONAL third root key, additive at format version 1 — **never** a version bump. §5.3's
never-rewrite rule protects a *valid* `.meta`, but a version bump would still nil every *other* asset's
identity on an older build the moment it reads any v2 sidecar (`parseMeta` rejects an unrecognised
`version` outright, and §5.3 then forbids repairing the result) — an additive optional key degrades
instead: an older build reads the GUID correctly, warns once, and loses only the settings, which it
could not have honoured anyway. Present only when an asset's import settings differ from its
importer's defaults; omitted entirely otherwise, so a freshly-created sidecar is unaffected and §5.5's
65-byte worked example stays exact.

| Key | Kind | Required (once `importer` is present) | Rule |
|---|---|---|---|
| `importer.name` | string | yes | the importer's registered identity, e.g. `"gltf"` or `"fbx"` |
| `importer.version` | number, integral | yes | the importer's own format version at write time |
| `importer.settings` | object | yes | four keys, below |
| `importer.settings.scale` | number | yes | a user-intent multiplier; honoured even if zero or negative — NEVER clamped |
| `importer.settings.importMaterials` | boolean | yes | |
| `importer.settings.importAnimations` | boolean | yes | |
| `importer.settings.importSkins` | boolean | yes | |

**Engagement, not validity, is the signal.** A present-but-malformed block (a missing key, a wrong
type, a non-finite `scale`) never invalidates the asset's identity — `version` and `guid` are
unaffected and the parse still succeeds. It surfaces only through two fields a caller reads together:
`importer` disengaged (no value) and `importerMessage` non-empty (§5.4's importer-block catalog). This
is the one asymmetry in the whole format: everywhere else a malformed root key is fatal; here it costs
a user their settings, never their asset.

**A malformed `importer` key is reported exactly like any other unrecognised root key** (§5.1's
unknown-key rule) — it is not a key this build actually understood, so it is not exempted from that
list. Only a block that *engages* (every required field present and well-typed) is excluded from it;
an unknown key nested inside the block, or inside `settings`, is reported as a DOTTED PATH through the
same success-only warning §5.4 defines at the root, and does not itself stop the block from engaging.

**Forward compatibility.** A `.meta` carrying this block, read by an older build with no notion of
`importer` at all, still reads the GUID correctly and reports `importer` as a single unknown-key
warning — §5.1's additive-evolution guarantee, applied to this key.

### 5.10 The scan's visible set (task E.4.4)

> Enforced in code by `isIgnoredAssetName` and `isScannableAssetName` in `editor/src/asset_meta.cpp`,
> over the roster declared in `editor/include/aero/editor/asset_meta.hpp`;
> `tests/editor/asset_meta_test.cpp`'s `IX` and `AM` batteries are their machine-checkable form.

A **file** under the assets root is given an identity — a GUID, a `.meta`, a content hash and a cache
entry — **iff none of these three is true of its leaf name** (and the name is not empty):

| Class | Rule | Owner |
|---|---|---|
| hidden | a leading `.` | `isHiddenName` (`project_files.cpp`), applied by `listDirectory` |
| sidecar | the tail `.meta`, ASCII-case-folded, on a name longer than 5 bytes | `isMetaFileName` (§5.1) |
| ignored | the roster below | `isIgnoredAssetName` |

**A browser tile follows a different rule**, because the `Show hidden` checkbox is the user's to tick: a
sidecar or an ignored name **never** gets a tile, and a hidden name gets one **only while `Show hidden` is
ticked** — shown, but still never given an identity. Every other file gets a tile.

**The roster.** Exact names and tail suffixes are compared **ASCII-case-insensitively**, and a name
**equal** to a suffix matches it — the opposite edge from the sidecar rule, where `.meta` alone is a
sidecar of nothing.

| Kind | Entries |
|---|---|
| exact names | `Thumbs.db`, `desktop.ini` |
| tail suffixes | `.aero-tmp`, `.blend@`, `.bak`, `.tmp`, `.orig`, `.rej`, `~` |
| rule | `.blend` followed by one or more ASCII digits at the very end — Blender's rolling backups (`Save Versions`), `.blend1` … `.blend32` and beyond |

`.blend` with no trailing digit is an asset and is never ignored. `.aero-tmp` is the editor's own
atomic-write temp (§5.3's writes go through it). Nothing is on the roster that this project could not
trace to a tool's own documentation or source.

**Three consumers, one roster.** The **scan** refuses all three classes. The **Asset Browser's directory
listing** refuses sidecars and ignored names unconditionally; its `Show hidden` checkbox governs the hidden
class alone. The **watcher** sees exactly what the scan sees plus sidecars, by composition
(`isWatchableAssetName`), which is what keeps the two visible sets equal — an inequality there makes the
editor rescan forever. The whole-project search, the asset picker and thumbnails all read the scan's
records, so they follow it with no rule of their own.

**Directories are never ignored**, whatever they are called: a folder named `backup.bak` is listed, is
shown in the tree, and is scanned into.

**A name-freedom check never filters by the roster.** An ignored file still occupies its name on disk, so
every check that asks whether a name is free — `EditorApp`'s New Material path and the Asset Browser's New
Folder, Rename and Move — lists the directory unfiltered and treats every entry as taken, and so must any
future one. **Refusing an ignored name as the TARGET of a rename or a new folder is the opposite question,
and it is refused** (`AssetNameRefusal::IgnoredName`): a file given such a name would vanish from the
browser. The check sees a leaf and nothing else, so it refuses such a name for a folder the editor creates
or renames too — the same posture it takes toward a `.meta` or `.aero-tmp` folder name. A folder with such
a name that was made outside the editor is still listed and scanned, per the rule above.

**Files an earlier build already indexed.** A project scanned before this rule holds, for example,
`scene.blend1.meta` beside a `scene.blend1` this build ignores. The sidecar is still a sidecar, is
consumed by no asset, and is reported as an **orphan** — capped in `AssetScanReport::orphans`, WARNed once
per scan, and listed in the Asset Browser's Issues popup with a `Delete` button. **That button removes such a
sidecar even though the ignored file beside it is still present**: the refusal that protects a live asset
(*"the asset it describes exists again"*) applies whenever the name the sidecar describes is one the scan
could pair — a scannable name — and anything exists at that path, a folder or (on a case-insensitive
volume) a file differing only in case included; an ignored name never is. §5.3's rule is unchanged:
**a `.meta` whose asset is gone is never deleted by the scan.** The cache entry that build kept for the
file ages out exactly like any file that disappeared — retained with a growing `missing` count (§6.2) for
three scans and dropped on the fourth.

## 6. Asset import cache index v1

> Enforced in code by `editor/src/asset_cache.cpp` (the pure parse/write/change-detection half, task
> 3.1.2); `tests/editor/asset_cache_test.cpp` is its machine-checkable form, including a three-fixture
> golden battery (§6.7) mirroring §5.7's design.

### 6.1 Nature

Derived, machine-local, disposable. One file per project at `<projectRoot>/Library/asset-cache.json`,
never committed, never merged, never compared across machines. **This section's strictness policy is
deliberately the INVERSE of §5's** — §6.3 states the contrast in full.

### 6.2 Envelope

Three root keys, in this exact order on save.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1` |
| `hashAlgorithm` | string | yes | must equal `"murmur3-x64-128"` |
| `entries` | array of objects | yes | see below; sorted by `guid` on write |

`version` is validated first, then `hashAlgorithm`, then `entries`. Ten entry keys, in this exact
order on save.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `guid` | string | yes | exactly 32 hex digits, any case; **must not be nil** (the only field this format forbids nil for) |
| `path` | string | yes | project-relative, informational; a move updates it without invalidating the entry |
| `size` | number, integral | yes | bytes observed at the scan that produced this entry |
| `mtime` | number, integral | yes | OPAQUE, machine-local `file_time_type` ticks — see §6.5 |
| `contentHash` | string | yes | exactly 32 hex digits, any case; **MAY be all-zero** — the empty file's digest is a legitimate value, never rejected |
| `metaHash` | string | yes | same rule as `contentHash`, over the whole sidecar's bytes |
| `importer` | string | no, default `""` | "" until 3.2 registers an importer |
| `importerVersion` | number, integral | no, default `0` | |
| `dependencies` | array of strings | no, default `[]` | each element exactly 32 hex digits |
| `missing` | number, integral | no, default `0` | consecutive scans this entry's asset was absent (§6.6's grace) |

Canonical form is §1's, unchanged: UTF-8, no BOM, LF, 2-space indent, one trailing newline. Optional
keys are **always written**, never omitted when defaulted, so a reader never has to distinguish
absent from default.

### 6.3 Strictness

The envelope (`version`/`hashAlgorithm`/`entries`) is checked exactly like §5's: the first violation
discards the WHOLE document, and the next successful scan overwrites the file atomically — **nothing
in this format is ever deleted from disk: a discard means do not carry the entries forward.** Below
that, the policy inverts: a malformed **entry** is dropped silently (counted, never named) and every
other entry survives, and an unknown key at **either** level — root or entry — is ignored with no
warning of any kind, because a newer build wrote it and this build cannot act on it. §5's `.meta`
takes the opposite position on unknown keys (WARN + ignore) because a `.meta` is a committed,
human-visible file a user might want to know about; this index is neither.

### 6.4 Identity vs. content

The `guid` is §5's identity: stable, committed, path-independent. The `contentHash` is this section's
fingerprint: unstable by design, machine-derivable, never committed. Two different 128-bit values
with different lifetimes; never substitute one for the other.

### 6.5 The mtime field, and why it is a number

`mtime` is an opaque `file_time_type` tick count, never a calendar date and never comparable across
machines or filesystems. It is a JSON **number**, not a string, because this tree's JSON DOM
(`engine::JsonValue`) stores a number's validated lexeme verbatim and converts at access time, so a
19-significant-digit tick count (`> 2^53`) round-trips through `std::to_chars`/`std::from_chars`
exactly — a future parser that pre-parses numbers to `double` would silently corrupt every value past
`2^53`. This is F1's dependency, made explicit: the minimal golden fixture (§6.7) pins its `mtime` at
19 digits on purpose, so that regression is caught the moment it is introduced.

### 6.6 Canonicalization

Entries sorted by `guid`; key order fixed at both levels; never sorted by content. Determinism is
load-bearing — the index is written only when its text differs from the text it was read from (task
3.1.2's D15), so a non-deterministic writer would reintroduce a per-scan write.

### 6.7 Golden fixtures

`tests/fixtures/assets/cache-minimal.json`, `cache-dependencies.json` and `cache-damaged.json` —
content pins with **no regeneration path whatsoever** (§5.7's design, a second application), plus the
standing warning restated: bytes are necessary and never sufficient, so every byte-fixpoint case is
paired with a semantic case that reads the fixture without re-deriving it.

### 6.8 Scope of v1

No cooked artifacts (a future task adds an `artifacts` key, additively). No per-importer settings
(§5's `.meta` owns user intent once 3.2 defines it). No cross-project sharing, no shared cache server,
no artifact deduplication by hash.

### 6.9 Error catalog

Envelope errors discard the whole document.

| Stage | Message |
|---|---|
| JSON | *(verbatim from the JSON parser, with position)* |
| Envelope | `asset cache root must be a JSON object (found <kind>)` |
| Envelope | `missing required key "version"` |
| Envelope | `"version" must be an integer (found <kind-or-lexeme>)` |
| Envelope | `unsupported asset cache format version <N> (this build reads version 1)` |
| Envelope | `missing required key "hashAlgorithm"` |
| Envelope | `"hashAlgorithm" must be a string (found <kind>)` |
| Envelope | `unsupported hash algorithm "<X>" (this build writes "murmur3-x64-128")` |
| Envelope | `missing required key "entries"` |
| Envelope | `"entries" must be an array (found <kind>)` |

A per-**entry** failure is silent and counted (`droppedEntries`/`droppedDependencies`), never a
message — §6.3's inversion of §5's policy.

### 6.10 The project trash (task E.4.3)

> Written by `Delete` in the Asset Browser, through
> `editor/src/asset_actions.cpp`'s `executeAssetOpPlan`. **This is a LAYOUT, not a format:** nothing
> reads it back, so it has no magic, no version field and no evolution policy, and none of §1's
> versioning rules applies to it. It is a subsection of §6 because `Library/` is §6's own directory.

**What it is.** `<projectRoot>/Library/Trash/<NNNN>/<original assets-relative path>` — one directory
per delete operation.

```
<projectRoot>/
  Library/                 # 3.1.2 -- machine-local derived data, .gitignore'd with "*"
    asset-cache.json
    Trash/
      0001/
        textures/wood.png
        textures/wood.png.meta
      0002/
        textures/            <- a whole folder, moved by ONE rename
```

**The sequence rule.** Four zero-padded digits, probe-allocated as the first `NNNN` that does not
exist, starting at `0001` and bounded at `MAX_TRASH_SEQUENCE` (9999). Exhaustion is surfaced as one
`AERO_LOG_WARN` naming the directory and refusing the delete — never a reused sequence, which would
put two deletes of the same path in one folder, where the second collides with the first.

**A counter, and deliberately NOT a timestamp.** `currentFileTimeTicks()` is opaque
`file_time_type` ticks and never a date (§6.5 above already says so), a wall clock would be
non-deterministic and therefore untestable, and one-second resolution would collide anyway.

**The preserved-path rule.** The original **assets-relative** path is preserved inside the sequence
directory, so the trash is self-documenting about where a file came from — which is what a manual
recovery actually needs. The `.meta` sidecar travels beside its asset, so putting both back restores
the asset's identity unchanged.

**Nothing reads it back.** No restore command, no index, no manifest, no parser. That is what makes
this a layout rather than a format.

**It is invisible by rules that already existed.** `Library/` is excluded from the scan by canonical
path (`asset_database.cpp:193`), from the watcher by the same (`asset_watcher.cpp:306`), and from git
by 3.1.2's `LIBRARY_GITIGNORE_TEXT`. **No new exclusion is added anywhere**, and
`asset_actions_test.cpp`'s `AA45(f)` asserts the trash path begins with `ASSET_CACHE_DIR_NAME` —
compared against the constant and never against the literal `"Library"`, so changing that constant
moves the claim with it.

**Same volume by construction.** `assetsRoot()` is `<projectRoot> + '/' + paths.assets`, so the trash
and the assets tree are under one root and one `rename` suffices. A cross-device failure surfaces as
an `error_code` and becomes `RenameFailed` carrying the OS's own text — handled generically, with no
special case and no `#if`.

**The accepted costs, stated rather than discovered.** Deleting frees no disk space; the trash grows
until emptied by hand; there is no *Empty Trash* command. A future one is a `remove_all` **scoped to
`Library/Trash/`**, which is exactly the *"deliberate, reviewed relaxation that deletes ONLY inside
`Library/`"* that `check-project-no-delete.sh`'s own header already licenses.

## 7. Blender export provenance record v1

> Enforced in code by `editor/src/blender_tool.cpp` (`parseExportProvenance` /
> `writeExportProvenanceText` / `provenanceMatches`, task 3.2.4);
> `tests/editor/blender_tool_test.cpp` is its machine-checkable form, and
> `tests/editor/blender_service_test.cpp` exercises it end to end through `ModelImportSession`.

### 7.1 Nature

Derived, machine-local, disposable. One file per converted `.blend`, at
`<projectRoot>/Library/BlenderExports/<guid>.json`, never committed, never merged, never compared
across machines. **Its strictness policy follows §6's, not §5's:** a wrong `version`, a missing key or
unparseable text is a **miss** — the artifact is re-converted — and never a repair. Losing it costs one
re-conversion, not an identity.

**The path is shared with the run's own STATUS document, and that is deliberate.** Blender's export
script writes `<guid>.json` as its status report; on a successful import the provenance record
*overwrites* it. A half-finished run therefore leaves a document `parseExportProvenance` rejects, which
is exactly the "no valid cache entry" answer the next selection needs. Two paths would add a fifth file
per asset for no gain.

### 7.2 Envelope

Nine root keys, in this exact order on save.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1`; validated first |
| `guid` | string | yes | exactly 32 hex digits — the `.blend`'s own asset GUID; **informational** |
| `sourcePath` | string | yes | project-relative path of the `.blend`; **informational** |
| `sourceHash` | string | yes | exactly 32 hex digits — the `.blend`'s content hash |
| `blenderPath` | string | yes | the binary that produced the artifact; **informational** |
| `blenderVersion` | string | yes | as Blender prints it (`"5.2.0 LTS"`) |
| `scriptVersion` | number, integral | yes | `BLENDER_SCRIPT_VERSION` at the time of export |
| `settingsFingerprint` | string | yes | exactly 32 hex digits — see §7.4 |
| `artifactBytes` | number, integral | yes | size of the `<guid>.glb` produced; **informational** |

### 7.3 Identity vs content — what is COMPARED

Only **four** fields decide staleness, and one of them conditionally:

| Field | Compared |
|---|---|
| `sourceHash` | always |
| `scriptVersion` | always |
| `settingsFingerprint` | always |
| `blenderVersion` | **only when a version is known** — see below |
| `guid`, `sourcePath`, `blenderPath`, `artifactBytes` | **never** |

`sourcePath` and `blenderPath` being informational is what makes the record survive a move: the cache is
keyed by GUID, never by path (3.1.2 D11), so relocating a `.blend` together with its sidecar does not
invalidate its conversion.

**The conditional version rule.** A pure cache hit has probed nothing, so the *expected* Blender version
is empty and the field is not compared at all — which is what makes "selecting an unchanged `.blend`
spawns zero processes" literally true, since comparing a version you have not probed would require
probing, and a probe is a process. The recorded value is still *displayed*. Once anything in the session
has probed a version, every later evaluation compares it, so an upgrade is caught within a session.
**The accepted cost, stated rather than discovered later:** convert with one Blender, upgrade, restart
the editor, select the `.blend` — the artifact is served from cache and the panel names the old version.
It is not re-converted until something else triggers a probe. Zero processes on a hit is worth more than
catching an upgrade one selection early, the artifact is a valid glTF either way, and `Re-import` is one
click away.

### 7.4 Canonicalization

Written by `writeTextFileAtomic` only, from `ModelImportSession` only, and **only after the artifact has
been read back and imported successfully**. A killed, timed-out, failed or unusable run leaves any
previous record untouched. Key order is fixed and the document ends in exactly one `\n`, so a re-write
of unchanged data is byte-identical.

`settingsFingerprint` is `formatContentHash(hashBytes(writeMetaText(Guid{}, settings)))` — a **pure
function of `ImportSettings` alone**, since it uses a nil GUID and the default importer identity. Reusing
`.meta`'s own serializer is the point: a future `ImportSettings` field enters the fingerprint
automatically. Strictly it is not required for correctness today (what is cached is the GLB, and `scale`
is applied during *import*); it exists so that a future Blender-**side** option cannot be added without
the invalidation already being in place.

### 7.5 Machine-local, derived, disposable, never committed

`Library/` already carries a `.gitignore` containing `*`, and is excluded from both the asset scan and
the file watcher by the project root's canonical path — so this directory is invisible to both walks
with no code change, and an artifact written there cannot start a rescan loop. A re-export overwrites
the same paths, so the directory holds at most one artifact set per `.blend` in the project, forever,
with **no deletion anywhere in the task**.

---

## 8. Editor tool preferences v1

> Enforced in code by `editor/src/blender_tool.cpp` (`parseToolPrefs` / `writeToolPrefsText`, task
> 3.2.4); `tests/editor/blender_tool_test.cpp` is its machine-checkable form.
>
> Task E.3.2 adds a second, independent machine-local envelope beside this one: **§8.5**, the editor
> UI preferences (`editor_prefs.json`). It is a different file with its own version, exactly as §4.9's
> recent-projects envelope is a different file from §4's project manifest.

### 8.1 Nature

Machine-local, derived from a user's own choice, disposable. **One file per MACHINE**, not per project,
at `SDL_GetPrefPath("AeroEngine", "AeroEditor") + "editor_tools.json"` — beside `recent_projects.json`,
and for the identical reason: an installed tool's path is a property of a machine, not of a project.
Putting it in `project.json` would hand every teammate a path that does not exist on their machine.

### 8.2 Envelope

Two root keys, in this exact order on save.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1`; validated first |
| `blenderPath` | string | no | absolute path to a Blender binary; `""` (or absent) means "detect automatically" |

A **missing file** is empty preferences, **silently** — that is the normal state on a machine where the
user has never used `Locate…`. A file that **exists but does not parse**, or carries a wrong `version`,
is empty preferences **plus one warning**, emitted from `editor_app.cpp` and nowhere else. A non-string
`blenderPath` is a parse failure, not a coerced empty value.

### 8.3 Identity vs content

There is no identity here at all: the file is a single preference. Losing it costs one re-detection.
Written **only** when the user picks a path with `Locate…`, or clears it with `Re-detect` (which writes
`""`). It is in no project, is never touched by the asset scan, and never appears in a repository.

### 8.4 Canonicalization

`writeTextFileAtomic`, fixed key order, exactly one trailing `\n`; re-parses equal.

### 8.5 The editor UI preferences envelope

**Nature.** Machine-local, per-user, derived from a taste, disposable. **One file per MACHINE**, not
per project, at `SDL_GetPrefPath("AeroEngine", "AeroEditor") + "editor_prefs.json"` — beside
`recent_projects.json` (§4.9) and `editor_tools.json` (§8.1), and for the identical reason: a UI
preference is a property of a person at a machine, not of a project. Putting it in `project.json`
would hand every teammate a taste. It is a **separate file from `editor_tools.json`** rather than a
second key in it, because `BlenderService::setOverridePath` writes that file whole from a fresh
struct, so any second key there is reset to its default by every `Locate…` and every `Re-detect`.

**Envelope.** Twenty root keys, in this exact order on save; the four position and size keys are written only when
the window has one.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1`; validated first |
| `focusFollowsSelection` | bool | no | absent means `true` — the shipping behaviour. A non-bool is a parse failure, never a coerced value |
| `snapEnabled` | bool | no | absent means `false` (task E.6.2): the gizmo snaps only while Cmd/Ctrl is held. While `true`, holding the modifier releases the snap instead. A non-bool is a parse failure |
| `snapTranslateStep` | number | no | absent means `0.5` (world units). Must be finite and in `[0.001, 1000]`; an out-of-range, zero, negative or non-number value is a parse failure, never a clamped value |
| `snapRotateStepDegrees` | number | no | absent means `15` (degrees). Must be finite and in `[0.1, 180]`; otherwise a parse failure |
| `snapScaleStep` | number | no | absent means `0.1`. Must be finite and in `[0.001, 100]`; otherwise a parse failure |
| `windowFullScreen` | bool | no | absent means `true` (task F.2.1): a first run opens full screen. A non-bool is a parse failure |
| `windowMaximized` | bool | no | absent means `false`. Only meaningful with `windowFullScreen` `false`. A non-bool is a parse failure |
| `windowX` | number, integral | no | absent means no remembered position. Paired with `windowY`: one without the other is a parse failure. In `[-32768, 32768]`; a float lexeme such as `1920.0`, a string or an out-of-range value is a parse failure |
| `windowY` | number, integral | no | as `windowX` |
| `windowWidth` | number, integral | no | absent means no remembered size. Paired with `windowHeight`. In `[1, 32768]`; otherwise a parse failure |
| `windowHeight` | number, integral | no | as `windowWidth` |
| `viewportProjection` | string | no | absent means `"perspective"` (task F.2.2). Exactly `"perspective"` or `"orthographic"`, case included; any other string or a non-string is a parse failure |
| `viewportFovDegrees` | number, integral | no | absent means `60`. In `[10, 120]`; a float lexeme such as `60.0`, a string or an out-of-range value is a parse failure. Only the Perspective projection uses it |
| `viewportTonemap` | string | no | absent means `"aces"`. Exactly `"none"`, `"reinhard"` or `"aces"`, case included; otherwise a parse failure |
| `viewportExposure` | number | no | absent means `1`. Finite and in `[0.015625, 64]` (`2^-6` to `2^6`); an out-of-range, non-finite or non-number value is a parse failure, never a clamped value |
| `viewportGrid` | bool | no | absent means `true`. A non-bool is a parse failure |
| `viewportGizmos` | bool | no | absent means `true`. A non-bool is a parse failure |
| `viewportViewAxis` | bool | no | absent means `true`. A non-bool is a parse failure |
| `viewportStats` | bool | no | absent means `true`. A non-bool is a parse failure |

A **missing file** is default preferences, **silently** — the normal state on a machine where the
user has never opened the View menu. A file that **exists but does not parse**, or carries a wrong
`version`, is default preferences **plus one warning**, emitted from `editor_app.cpp` and nowhere
else. An **absent key** is its default and is not a failure, which is what makes appending a key to
this file a non-breaking change with no version bump: E.6.1's editor theme and the standing
"persist the viewport toggles per user" handoff both land here as one key each.

A parse failure is all-or-nothing: one bad snap step resets **every** preference to its default,
`focusFollowsSelection` included, with the one warning — the editor's own toolbar clamps a step into
its range before it commits, so a file this build wrote never holds one. The toggle is written when it
is clicked; a step when its edit ENDS (a request, or the field's deactivation-after-edit), never on a
live drag frame. A step still being typed or dragged when the editor quits is discarded, like any uncommitted
field: its edit never ended, so it was never committed.

**A file is only read and written by an editor instance that owns the user's persisted UI state** —
`EditorAppConfig::persistLayout`. With `persistLayout` false the path resolves to `""`, and an empty
path reads nothing and writes nothing: the preference is session-only and starts at its default.

**Identity vs content.** There is no identity here at all: the file is a bag of tastes. Losing it
costs one re-tick of a checkbox. Written **only when a value changes** — never per frame, and never
on a tick that merely read it. It is in no project, is never touched by the asset scan, and never
appears in a repository.

**Canonicalization.** `writeTextFileAtomic`, `JsonWriter`'s default configuration (pretty, 2-space),
fixed key order with `version` first, exactly one trailing `\n`; re-parses equal. Two writes of the
same value produce byte-identical files.

---

## 9. Cooked mesh container v1 (`.aeromesh`)

> Enforced in code by `engine/assets` (`cooked_mesh.{hpp,cpp}` = the format and its parser,
> `mesh_cook.{hpp,cpp}` = the producer, task 3.3.1); the doctest batteries in
> `tests/cooked_mesh_test.cpp` and `tests/mesh_cook_test.cpp` are its machine-checkable form, and
> `tests/cooked_mesh_golden.hpp` holds three byte-level goldens. Produced by `aero_cooker mesh`.

### 9.0 Scope, and what does and does not carry over from section 1

**This is the first BINARY format in this document.** Section 1's canonical-**text** rules — UTF-8, no
BOM, LF newlines, 2-space indent, key order, member omission, and the two round-trip guarantees — **do
not apply to it**. There is no text to canonicalize and no key to order; the equivalent guarantees are
restated for bytes in 9.10.

Section 1's **versioning** policy and `docs/04:51` **do** apply, unchanged: the format carries a
version field from day one, and it may break without migration until v1.0. Section 1's strictness
table also does not carry over, and the inversion is deliberate: a JSON envelope WARNs on an unknown
key so old readers keep loading newer files, while this format **refuses** a non-zero reserved field
outright (9.11 says why).

**What v1 stores:** geometry only — interleaved vertex blobs at GPU stride, one index buffer, an
axis-aligned box per submesh and one for the model, plus each submesh's source coordinates and
material index. **What it does not store:** node hierarchy, materials, images, skeletons and inverse
bind matrices — which, since task 3.5.1, live in section 12's sibling container (`.aeroskel`) — and
animation, which, since task 3.5.2, lives in section 13's sibling container (`.aeroanim`). A consumer
that instantiates a cooked mesh with no hierarchy therefore puts every submesh at the origin.
**That gap was decided at task 3.1.5**: the editor materializes an imported model's node tree into
scene entities at drop time, so placement lives in the scene file rather than in a cooked container,
and nothing is baked into vertices. The residual for a consumer **without** an importer, a script's
runtime `spawn()`, closed at task 4.4.4 with the `.aeroprefab` (section 17), which carries an entity
tree as text; a binary form waits for cooked scenes (section 17.6).

The container is **platform-independent**: there is no platform field and no `--platform` flag. That
changes for textures at task 3.3.2, where BCn/ASTC/ETC2 diverge.

### 9.1 Conventions

- **Little-endian, DECLARED rather than "native".** All three target hosts are little-endian; the
  writer and the reader do explicit byte assembly through eight `constexpr` primitives
  (`putU16`/`putU32`/`putU64`/`putF32` and their `get*` inverses) whose endianness is a
  `static_assert`, not a test. A big-endian mistake is a **build failure**.
- **Floats are IEEE-754 binary32**, moved bit for bit via `std::bit_cast` and a little-endian store.
  The cook performs no floating-point *arithmetic* on vertex data at all: bounds folding is
  comparison-and-select.
- **Offsets and byte lengths are `u64`; counts are `u32`.**
- **Alignment.** Every **stored** offset — each `CookedSection::vertexDataOffset` and the header's
  `indexDataOffset` — is a multiple of **16**, as is `totalBytes`, and every gap between regions is
  zero-filled. **The three tables are packed with no padding, at implicit 8-byte-aligned starts the
  reader derives**, so with an odd `attributeCount` the section table legitimately begins at 104 and
  the submesh table at 136. Nothing is lost by that: no record is ever `memcpy`'d or cast, every field
  goes through the `get*` primitives, so table alignment has no correctness meaning. The two **bulk**
  regions are the ones a consumer hands to an upload call, and those are the two that are 16-aligned.
- **`sizeof` is never taken of an on-disk record.** The four `COOKED_MESH_*_BYTES` constants (96 / 8 /
  32 / 64) are the only sizes: a struct's size is a compiler's opinion and a format's is not.

### 9.2 The header — 96 bytes at offset 0

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 8 | `char[8]` | `magic` | `AEROMESH`, ASCII, **no NUL terminator** |
| 8 | 4 | `u32` | `formatVersion` | must equal `1`; a different value is refused |
| 12 | 4 | `u32` | `cookerVersion` | the producing cooker's version. **Informational** — never gates a parse |
| 16 | 8 | `u64` | `sourceGuid.hi` | the source asset's GUID, high half first |
| 24 | 8 | `u64` | `sourceGuid.lo` | the low half. The nil GUID (both zero) is legal |
| 32 | 4 | `u32` | `reservedFlags` | **must be 0** — a non-zero value is a refusal (9.11) |
| 36 | 4 | `u32` | `sectionCount` | ≤ `MAX_COOKED_SECTIONS` |
| 40 | 4 | `u32` | `submeshCount` | ≤ `MAX_COOKED_SUBMESHES` |
| 44 | 4 | `u32` | `indexCount` | total indices in the file's single index buffer; ≤ `MAX_COOKED_INDICES` |
| 48 | 4 | `u32` | `indexType` | `0` = `Uint16`, `1` = `Uint32`. Any other value is refused |
| 52 | 4 | `u32` | `attributeCount` | ≤ `MAX_COOKED_ATTRIBUTES` |
| 56 | 8 | `u64` | `totalBytes` | **must equal the buffer's own size** |
| 64 | 12 | `f32[3]` | `boundsMin` | model-space minimum, x/y/z |
| 76 | 12 | `f32[3]` | `boundsMax` | model-space maximum, x/y/z |
| 88 | 8 | `u64` | `indexDataOffset` | absolute, a multiple of 16 |

`indexDataOffset` is **stored rather than derived** for two reasons: "the end of the last section's
padded region" has no answer when `sectionCount == 0`, and every other region in this file states its
own position, so deriving one would be the odd case out.

A file with **zero sections and zero submeshes** is legal: the header alone, 96 bytes, `indexType`
`Uint16` (vacuously), `indexDataOffset` 96, `totalBytes` 96, and a **point box at the origin** rather
than an inverted sentinel whose centre would be NaN. That is what a model whose every primitive was
dropped produces — an asset that exists must have an artifact.

### 9.3 The attribute table — 8 bytes per record, at offset 96

`attributeCount` records, packed. A section names a contiguous slice of this one table.

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 2 | `u16` | `semantic` | a `CookedVertexSemantic` code (9.6). `>= 8` is refused |
| 2 | 2 | `u16` | `format` | a `CookedVertexFormat` code (9.6). `> 3` is refused |
| 4 | 4 | `u32` | `offset` | bytes from the start of a vertex; must lie wholly inside the stride |

### 9.4 The section table — 32 bytes per record

`sectionCount` records, packed, immediately after the attribute table (so at `96 + 8 ×
attributeCount`). One section per distinct attribute set.

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 4 | `u32` | `firstAttribute` | index into the attribute table |
| 4 | 4 | `u32` | `attributeCount` | **must be ≥ 1**; `[firstAttribute, +attributeCount)` must lie inside the table |
| 8 | 4 | `u32` | `vertexStride` | **must be non-zero and a multiple of 4** |
| 12 | 4 | `u32` | `vertexCount` | ≤ `MAX_COOKED_VERTICES` |
| 16 | 8 | `u64` | `vertexDataOffset` | absolute, a multiple of 16 |
| 24 | 8 | `u64` | `vertexDataBytes` | **must equal `vertexCount × vertexStride`** |

Within one section, **no semantic may appear twice**, and every attribute must fit inside the stride.

### 9.5 The submesh table — 64 bytes per record

`submeshCount` records, packed, immediately after the section table. One submesh per cooked source
primitive.

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 4 | `u32` | `sectionIndex` | `< sectionCount` |
| 4 | 4 | `u32` | `firstIndex` | in index **units**, into the file's single index buffer |
| 8 | 4 | `u32` | `indexCount` | `[firstIndex, +indexCount)` must lie inside the header's `indexCount` |
| 12 | 4 | `u32` | `materialIndex` | preserved verbatim from the source; `0xFFFFFFFF` means none |
| 16 | 4 | `u32` | `sourceMeshIndex` | the **position** in `ImportedModel::meshes` — see below |
| 20 | 4 | `u32` | `sourcePrimitiveIndex` | the position in that mesh's `primitives` |
| 24 | 8 | `u64` | `reserved0` | **must be 0** |
| 32 | 12 | `f32[3]` | `boundsMin` | this submesh's own box, model space |
| 44 | 12 | `f32[3]` | `boundsMax` | |
| 56 | 8 | `u64` | `reserved1` | **must be 0** |

**`sourceMeshIndex` is the POSITION in `ImportedModel::meshes`, not `ImportedMesh::localId`.** The two
coincide for glTF and OBJ and **differ for FBX**, where `localId` is a raw ufbx `typed_id` rather than
a dense index. The position is what a consumer can actually resolve — it is the same value
`ImportedNode::meshIndex` holds.

**Indices are SECTION-RELATIVE.** A submesh's indices address vertices within its own section, not
within the file, which is what lets one index buffer serve every section and what makes the width
decision (9.7) depend on the largest *section* rather than on the file total.

### 9.6 The frozen enums

**These values are part of the format and never change.** They are deliberately independent of
`rhi::VertexFormat`, whose fifteen enumerators have implicit values: reordering that enum is a legal,
invisible change today, and writing its values into a file would make every previously-cooked artifact
silently decode wrong afterwards.

`CookedVertexSemantic` (`u16`) — the codes mirror `editor::VertexAttribute`'s **bit positions**
exactly, so "bit *n* set" means "semantic *n* present":

| Code | Semantic | Format | Bytes | Source in `ImportedPrimitive` |
|---|---|---|---|---|
| 0 | `Position` | `Float3` | 12 | `positions` — **mandatory**; a primitive without it is dropped |
| 1 | `Normal` | `Float3` | 12 | `normals` |
| 2 | `Tangent` | `Float4` | 16 | `tangents`; `.w` is the bitangent sign, preserved, never normalized |
| 3 | `TexCoord0` | `Float2` | 8 | `uv0` |
| 4 | `TexCoord1` | `Float2` | 8 | `uv1` |
| 5 | `Color0` | `Float4` | 16 | `colors`, linear RGBA |
| 6 | `Joints0` | `Uint4` | 16 | `joints`, widened `u16 → u32` losslessly |
| 7 | `Weights0` | `Float4` | 16 | `weights` |

`CookedVertexFormat` (`u16`): `0 = Float2` (8 bytes), `1 = Float3` (12), `2 = Float4` (16),
`3 = Uint4` (16).

`CookedIndexType` (`u32`): `0 = Uint16` (2 bytes), `1 = Uint32` (4).

The semantic → format mapping above is **total and frozen**: minimum stride 12 (position only),
maximum stride 104 (all eight). `Joints0` is `Uint4` rather than a `u16 × 4` because `rhi::VertexFormat`
has no unsigned-16×4 enumerator and `UByte4Norm` is *normalized* and therefore wrong for an index — so
a skinned vertex pays 8 bytes it does not need. The fix is `CookedVertexFormat::UShort4` beside a new
`rhi::VertexFormat::UShort4`, and per 9.11 that is a **`formatVersion` bump**.

### 9.7 Layout, ordering and regions

**Ordering rules, all three normative:**

1. **Submeshes are emitted in ascending `(attributeMask, sourceMeshIndex, sourcePrimitiveIndex)`
   order**, never in the caller's input order. The mask is the *surviving* attribute set (9.8).
2. **Sections are emitted in ascending mask order**, which falls out of rule 1: equal masks are
   adjacent after the sort, so one linear pass builds every section.
3. **Within a section, attributes are laid out in ascending semantic code**, with offsets accumulated
   in exactly that order and **no padding between attributes** — every v1 format's size is a multiple
   of 4, so the stride is one too.

**The index width is a file-level decision:** `Uint16` if every section has `vertexCount <= 65536`,
otherwise `Uint32`. The bound is `<=`, not `<`: a section with exactly 65536 vertices has a maximum
index of 65535, which `Uint16` represents.

**Regions, in file order:** header, attribute table, section table, submesh table, then **one vertex
region per section in section order** — each starting at the next multiple of 16, each exactly
`vertexCount × vertexStride` bytes — then the **index region**, again at the next multiple of 16,
`indexCount × indexTypeBytes` bytes. `totalBytes` is that cursor rounded up to the next multiple of
16. **Every gap is zero-filled.** Inter-region padding is *computed*, not unconditional: a region that
already ends on a multiple of 16 is followed by no padding at all.

### 9.8 What the cook drops and what it demotes

The producer drops **whole primitives** and demotes **whole attributes**, never anything partial. Five
arms, each producing one capped warning that names its source coordinates:

| Condition | Action |
|---|---|
| `positions` empty, `indices` empty, `indices.size() % 3 != 0`, or any index ≥ `positions.size()` | the primitive is dropped whole |
| any position component non-finite | the primitive is dropped whole |
| an optional array is non-empty but its length ≠ `positions.size()` | that attribute is treated as absent; the primitive still cooks |
| exactly one of `joints`/`weights` survives the rule above | **both** are treated as absent — half a skin is worse than none |
| two primitives share the ordering key `(mask, sourceMeshIndex, sourcePrimitiveIndex)` | one warning; **nothing is dropped** (9.10) |

Non-finite values in attributes *other than* positions are copied through verbatim: they participate
in no computation, their bits are moved rather than derived, and refusing them would drop geometry
over a shading artifact.

**Bounds** are folded with `std::min`/`std::max`, **accumulator first**, over every position
**written** — not over the subset an index reaches — so a submesh's box equals its source
`ImportedPrimitive::bounds` bit for bit. The model box is the union of the **emitted** submeshes'
boxes, so a dropped or cap-refused primitive contributes nothing to it.

### 9.9 The caps

Seven constants, enforced by **both** the writer and the parser.

| Constant | Value | Why |
|---|---|---|
| `MAX_COOKED_SECTIONS` | 128 | exactly the number of representable layouts: `Position` is mandatory, so a mask has at most 2⁷ values. Exists **for the parser** — well-formed input can *reach* it and can never *exceed* it, so the cook's own arm for it is unreachable defence in depth |
| `MAX_COOKED_ATTRIBUTES` | 1024 | 128 sections × 8 semantics; unreachable from the cook for the same reason |
| `MAX_COOKED_SUBMESHES` | 65536 | one per cooked source primitive |
| `MAX_COOKED_VERTICES` | 8 000 000 | mirrors the importer's `MAX_VERTICES_PER_MODEL` |
| `MAX_COOKED_INDICES` | 24 000 000 | mirrors the importer's `MAX_INDICES_PER_MODEL` |
| `MAX_COOKED_MESH_BYTES` | 2 GiB | a cheap parser early-out. It can never refuse a legitimately cooked artifact: the two caps above bound the largest legal file at `8000000 × 104 + 24000000 × 4` ≈ 928 MB |
| `MAX_COOK_WARNINGS` | 20 | mirrors `MAX_IMPORT_WARNINGS`; the *list* is capped, the *total* is not |

Exceeding a vertex, index or submesh cap produces a **truncated but complete and parseable** file: the
producer walks the sorted order, stops accepting at the first primitive that would violate any cap,
and reports one message per violated cap joined with `"; "`. It never emits a hole.

### 9.10 Determinism

The same input cooks to the same bytes across two runs, three toolchains and any ordering of the
input's own primitives. That is **structural**, not aspirational — six sources of divergence are closed
by construction:

1. **No struct `memcpy`, ever**, and no `reinterpret_cast` of a record pointer and no packed-struct
   pragma, so compiler padding, member reordering and alignment choices cannot reach the file.
2. **No hash container anywhere in `engine/assets`** — no `std::map`, `std::unordered_map`, `std::set`
   or `std::unordered_set` — so there is no iteration order for the output to depend on. Grouping is a
   sorted vector.
3. **All padding is explicitly zero**, because the output buffer is allocated zero-initialized.
4. **No timestamp, no path, no hostname, no user name, no build id.** The only provenance fields are
   `cookerVersion` (a compile-time constant) and the caller-supplied `sourceGuid`.
5. **Floats are re-emitted bit for bit.**
6. **Order-independence**, per 9.7's rule 1.

**Its one stated limit.** The ordering key `(mask, sourceMeshIndex, sourcePrimitiveIndex)` is unique
for everything the editor's own adapter produces — one entry per `(meshIndex, primitiveIndex)` — but
`cookMesh` is a public API over a caller-supplied span, and a caller *can* hand it two primitives with
an identical key. The sort is stable, so tied entries keep the input's relative order: **byte-identity
across a reordering holds exactly when the keys are distinct.** A repeated key produces one warning
naming the first collision and the total count; nothing is dropped, because dropping would lose
geometry over a caller's bookkeeping.

**One caveat on the model box, and it is a caveat about agreement, not about determinism.** The model
box is the union of the **emitted** submesh boxes folded in **emission** order — the sorted order of
9.7's rule 1 — and that cannot change: the model box is written into the header, so folding in the
caller's input order would make a shuffled input produce different header bytes, which is exactly what
order-independence forbids. An importer folds its own model box in **source** order instead.
`std::min` and `std::max` are order-independent for every pair of floats **except** `(+0.0f, -0.0f)`,
so the two folds can disagree in **the sign of a zero and nowhere else**. No box is wrong either way —
a ±0 bound is the same box — and no committed fixture in this repository carries a signed zero, which
is why the cooked and imported model boxes are currently bit-equal as well as geometrically equal.

Determinism *across platforms* is asserted by three committed byte goldens, the cook's own round-trip
cases on all three CI lanes, and the frozen manifest `tests/cooker/determinism.sha256`, which the
`cooker.golden_manifest` case checks in every build configuration on every lane and the dedicated
`cook-determinism` CI job re-checks against the three lanes' actually-produced artifacts (task 3.3.3).

### 9.11 Versioning and evolution

Two version fields, and they mean different things:

- **`formatVersion`** — bumped when an older **reader** can no longer read the file. The parser
  refuses any value it does not equal.
- **`cookerVersion`** — bumped when **the same input now cooks to different bytes**. It is a
  cache-invalidation signal and nothing else; it never gates a parse.

**Reserved space is a BREAKING extension point, not an additive one.** A non-zero `reservedFlags`,
`reserved0` or `reserved1` is a **parse refusal**, deliberately, as the inverse of section 1's
unknown-key WARN rule — and the consequence follows directly: **occupying a reserved field requires a
`formatVersion` bump**, not merely a `cookerVersion` one, because every v1 reader will refuse the
whole file. That refusal is the *intended* behaviour: it is exactly what stops a v1 reader silently
misreading a v2 file.

**Adding a semantic or format code is a `formatVersion` bump too**, for the same reason: the parser
refuses unknown codes with `BadLayout`.

**Appending a whole new region past `totalBytes` is not possible**, because `totalBytes` must equal the
buffer's own size.

The contrast with section 1 is deliberate, not an inconsistency. A JSON envelope can tolerate an
unknown key because the key has a *name* a reader can warn about and skip. A binary reserved field has
no name, no length prefix and no way to be skipped — and tolerating it forfeits the ability to ever
use it, because a v1 reader that ignored `reserved0` would keep happily misreading every v2 file.

### 9.12 The writer/reader asymmetry

The **writer** always zeroes every pad byte. The **reader** does not check that it did: a file whose
trailing padding is non-zero parses `Ok`. That is deliberate, so a future writer that pads differently
is not locked out of a format whose meaningful content it reproduced exactly.

Two further things the parser deliberately **does not** check, stated so their absence is not read as
an oversight:

1. **Individual index VALUES against their section's `vertexCount`.** That is O(`indexCount`) work on
   up to 24 million entries on every load, and the consumer that uploads to the GPU is where an
   out-of-range index is a driver concern. First-party cooked files are always in range — the cook
   validates every index it writes. The Phase 5 answer is an opt-in `parseCookedMeshStrict`, chosen by
   the caller, never forced on every load.
2. **Whether the vertex regions and the index region overlap each other or the tables.** Every read
   goes through `sectionVertexBytes`/`indexBytes`, both bounds-checked against the buffer, so an
   overlap is a wrong *picture*, never a memory error; refusing it needs an interval sort over up to
   129 ranges and buys nothing an attacker can use.

Everything the parser *does* check is a **subtraction** against a known-good size
(`length <= size && offset <= size - length`), never an addition that can wrap, and **nothing is
allocated before the count it is allocating for has been checked against a frozen cap**.

### 9.13 Error catalog

`parseCookedMesh` never throws, never reads a file and never logs. It returns one of ten statuses with
a human-readable message; the message is empty **iff** the status is `Ok`.

| Status | Cause |
|---|---|
| `Ok` | the buffer is a valid v1 container |
| `TooSmall` | fewer than 96 bytes — shorter than the header |
| `BadMagic` | the first eight bytes are not `AEROMESH` |
| `UnsupportedVersion` | `formatVersion` is not 1 |
| `ReservedNotZero` | `reservedFlags`, or a submesh's `reserved0`/`reserved1`, is non-zero |
| `SizeMismatch` | `totalBytes` does not equal the buffer's own size |
| `CapExceeded` | the buffer is over `MAX_COOKED_MESH_BYTES`, or a declared count is over its cap |
| `BadTable` | the three tables do not fit in the buffer; a section names attributes outside the table; or `indexType` is neither 0 nor 1 |
| `BadRange` | an offset/length pair leaves the buffer; a stored offset is not 16-aligned; `vertexDataBytes ≠ vertexCount × vertexStride`; a submesh names a section or an index range that does not exist |
| `BadLayout` | an unknown semantic or format code; a section with zero attributes, a zero stride, or a stride that is not a multiple of 4; an attribute outside its stride; or a semantic declared twice in one section |

### 9.14 Golden fixtures

Three byte-level goldens live in `tests/cooked_mesh_golden.hpp` as annotated in-source arrays, shared
by `aero_tests` and `aero_editor_shell_test` so there is one copy and no drift:

- **`COOKED_GOLDEN_EMPTY`, 96 bytes** — zero primitives. Simultaneously the valid empty file and the
  smallest buffer that is not `TooSmall`.
- **`COOKED_GOLDEN_TRIANGLE`, 272 bytes** — one position-only primitive. This is exactly
  `tests/fixtures/assets/triangle.gltf` imported at `Full` depth, so one golden pins the editor's
  adapter as well as the cook. Its section table starts at **104** and its submesh table at **136**,
  neither 16-aligned, which is 9.1's packed-table rule in bytes.
- **`COOKED_GOLDEN_MIXED`, 480 bytes** — two primitives supplied in **reverse** key order, so the
  array is simultaneously the golden and the order-independence proof. It pins ascending-mask section
  order, ascending-semantic attribute order, a non-nil GUID in both header halves, and the fact that
  inter-region padding is computed rather than unconditional.

**They are frozen.** A change to any layout rule, offset, ordering rule or padding rule fails them by
construction. If a golden has to change, the format changed — and that is a `formatVersion` decision,
not a test edit.

---

## 10. Cooked texture container v1 (`.ktx2`)

> Enforced in code by `engine/assets` (`cooked_texture.{hpp,cpp}` = the format and its parser,
> `texture_cook.{hpp,cpp}` = the producer, `bc_block.{hpp,cpp}` = the two block encoders, task 3.3.2);
> the doctest batteries in `tests/cooked_texture_test.cpp`, `tests/texture_cook_test.cpp` and
> `tests/bc_block_test.cpp` are its machine-checkable form, and `tests/cooked_texture_golden.hpp` holds
> four byte-level goldens. Produced by `aero_cooker texture`.

### 10.0 Scope — the first THIRD-PARTY format in this document

Sections 1–9 describe formats this project invented. **This one it did not.** The container is a strict
subset of Khronos **KTX2**, and a real one: `ktx info`, `ktx validate` and RenderDoc open these files.
Every field below is therefore a **fact extracted from `ktxspec.adoc`**, not a decision taken here, and
where our subset is narrower than the specification that narrowing is a **refusal** rather than a
reinterpretation.

Section 1's canonical-**text** rules do not apply, for the same reason they do not apply to section 9.
Section 9's byte rules do, and 10.10 restates the ones that differ.

**Section 9.0's forward reference is answered here.** It says the mesh container is
platform-independent and that "that changes for textures at task 3.3.2, where BCn/ASTC/ETC2 diverge".
The answer for v1 is: **there is still no platform field and no `--platform` flag**, because v1 emits
exactly one profile — desktop BCn. A flag with one legal value would be a promise the cooker cannot
keep. ASTC, ETC2 and the flag itself arrive together at task **6.3.1**, with the second profile.

**What v1 stores:** one 2D image, its full mip chain or its base level alone, in one of eight Vulkan
formats, plus the source asset's GUID, an orientation declaration and a writer id.
**What it does not store:** cubemaps, array layers, 3D/volume textures, incomplete mip chains,
supercompression of any kind (Basis/UASTC/ETC1S, Zstd, ZLIB), BC7, BC6H, and any per-texture cook
setting. Each is a refusal with a named owner in the task's own record, not an omission.

### 10.1 Conventions

- **Little-endian, DECLARED rather than "native"**, and formed through **section 9's eight `constexpr`
  primitives** (`putU16`/`putU32`/`putU64`/`putF32` and their `get*` inverses, in `cooked_mesh.hpp`).
  There is deliberately **no second set** in this subsystem: a second set is a second place for a
  big-endian mistake to hide, and the `static_assert` only protects the set it is attached to.
  `putF32`/`getF32` go unused here — this format has no float field — and that is not a reason to
  split the header.
- **NO FLOATING POINT ANYWHERE IN THESE FILES.** Not in the container, not in the cook, not in the
  encoders, not in the mip filter: no `float`, no `double`, no `<cmath>`, no runtime table generation.
  This is not a style rule. A float here is a **byte-identity hazard on three CI lanes** — FMA
  contraction differs between clang and MSVC, and libm differs between three C libraries — and task
  3.3.3 turns cross-platform byte-identity into a CI job for **both** cook kinds. (`<numeric>`'s
  `std::lcm` is integer-only and is the one exception the rule does not reach.)
- **Offsets and byte lengths inside the header are `u32`; the level index's three fields are `u64`**,
  because that is what the specification says, not because either width was chosen here.
- **Alignment: exactly one padding site per file** (10.4).
- **`sizeof` is never taken of an on-disk record.** `KTX2_HEADER_BYTES` (80), `KTX2_LEVEL_RECORD_BYTES`
  (24) and `KTX2_KVD_BYTES` (120) are the only sizes.

### 10.2 The header and Index — 80 bytes at offset 0

| Offset | Size | Type | Field | Value in v1 |
|---|---|---|---|---|
| 0 | 12 | `u8[12]` | `identifier` | `AB 4B 54 58 20 32 30 BB 0D 0A 1A 0A` — «KTX 20» wrapped in bytes that make a text-mode write corrupt the file at byte 0 rather than silently deeper in |
| 12 | 4 | `u32` | `vkFormat` | one of the eight of 10.7 and **nothing else** |
| 16 | 4 | `u32` | `typeSize` | **1**. The specification requires 1 for every `_BLOCK` format; the two RGBA8 formats have 1-byte channels, so 1 is right for all eight |
| 20 | 4 | `u32` | `pixelWidth` | 1 … `MAX_TEXTURE_DIMENSION` |
| 24 | 4 | `u32` | `pixelHeight` | 1 … `MAX_TEXTURE_DIMENSION` |
| 28 | 4 | `u32` | `pixelDepth` | **0** — 2D images only |
| 32 | 4 | `u32` | `layerCount` | **0** — no texture arrays |
| 36 | 4 | `u32` | `faceCount` | **1** — no cubemaps |
| 40 | 4 | `u32` | `levelCount` | the full chain or **1**; **never 0** (10.8) |
| 44 | 4 | `u32` | `supercompressionScheme` | **0**, always. A non-zero value is a parse refusal with its own status |
| 48 | 4 | `u32` | `dfdByteOffset` | exactly `80 + 24 × levelCount` |
| 52 | 4 | `u32` | `dfdByteLength` | 44, 60 or 92, decided by the format (10.5) |
| 56 | 4 | `u32` | `kvdByteOffset` | exactly `dfdByteOffset + dfdByteLength` |
| 60 | 4 | `u32` | `kvdByteLength` | **120**, always (10.6) |
| 64 | 8 | `u64` | `sgdByteOffset` | **0** |
| 72 | 8 | `u64` | `sgdByteLength` | **0** |

The parser refuses a `dfdByteOffset` or `kvdByteOffset` that is not *exactly* where the layout puts it.
The specification permits more freedom; a first-party cooked-asset reader does not need it, and a file
that disagrees with our own arithmetic is either corrupt or our own bug.

### 10.3 The level index and the mip level array — the ORDERING INVERSION

`levelCount` records of 24 bytes, packed, at offset 80:

| Offset | Size | Type | Field |
|---|---|---|---|
| 0 | 8 | `u64` | `byteOffset` — absolute into the file |
| 8 | 8 | `u64` | `byteLength` |
| 16 | 8 | `u64` | `uncompressedByteLength` — **equal to `byteLength`**, since the scheme is 0 |

**The index and the data run in opposite directions, and this is the single most likely place in the
whole format for an off-by-one.** `ktxspec.adoc` states both halves:

> *"The array is ordered starting with level_base (the level with the largest size images) at index 0"*

> *"Mip level data is ordered from the level with the smallest size images, level_p to that with the
> largest size images, level_base"*

So the record at index 0 describes the **largest** level, and it holds the **numerically largest**
`byteOffset` in the file. The offsets are **strictly decreasing** in index order; the last record's
offset is the smallest and equals the aligned end of the key/value data; the first record's
`byteOffset + byteLength` equals the file's total size. The writer computes the offsets in **reverse**
and stores them **forward**.

A level's dimensions are `max(1, pixelWidth >> level)` by `max(1, pixelHeight >> level)`, and its
`byteLength` is `ceil(w / blockWidth) × ceil(h / blockHeight) × blockBytes`. The parser recomputes both
and refuses a record that disagrees.

### 10.4 Alignment and the single padding site

Every level's `byteOffset` is a multiple of `lcm(blockBytes, 4)` — KTX2's own `mipPadding` rule, quoted
verbatim as *"between 0 and lcm(texel_block_size, 4) - 1 bytes of value 0x00"*, required exactly
because `supercompressionScheme` is 0.

**There is exactly ONE padding site in the whole file**: between the end of the key/value data and the
start of the *smallest* level, which is the first level written. Every level's `byteLength` is itself a
multiple of that alignment, so once the first written level is aligned every subsequent level start is
aligned automatically, and no gap can exist between two levels. The pad is `(A - kvdEnd % A) % A` bytes
of `0x00`, and it is zero for a file whose key/value data happens to end aligned (golden B).

**The parser checks the alignment of every level anyway**, not only the first: a hostile file is not
obliged to share our arithmetic.

### 10.5 The eight frozen Data Format Descriptors

Each format carries a DFD that **must byte-match the frozen table** for its `vkFormat`. Layout: 4 bytes
of `dfdTotalSize`, then six basic-block words, then 16 bytes per sample.

| Word | Composition |
|---|---|
| 0 | `vendorId` (0) \| `descriptorType` (0) << 17 |
| 1 | `versionNumber` (**2**) \| `descriptorBlockSize` << 16 |
| 2 | `colorModel` \| `primaries` (1, BT709) << 8 \| `transferFunction` << 16 \| `flags` (0, straight alpha) << 24 |
| 3 | `(blockW-1)` \| `(blockH-1)` << 8 \| `(blockD-1)` << 16 \| `(blockE-1)` << 24 |
| 4 | `bytesPlane0` (the block byte size), planes 1–3 above it |
| 5 | `bytesPlane4..7`, all zero |
| sample | `bitOffset` \| `(bitLength-1)` << 16 \| `channelId` << 24 ; `samplePosition` ; `sampleLower` ; `sampleUpper` |

`versionNumber` 2 is `KHR_DF_VERSIONNUMBER_1_4`, which `khr_df.h` notes *did not bump the block version
number* from 1.3 — so the byte is the same either way, and the label matters only to whoever reads a
future dfdutils that does bump it.

**Every table was DERIVED from `dfdutils`' own `createdfd.c`** (`createDFDCompressed`,
`createDFDUnpacked`, `writeHeader`, `writeSample`) with the enumerator values read out of `khr_df.h`,
then regenerated by compiling that file and dumping its output byte for byte. Deriving them by hand was
tried and is exactly how the two corrections below were nearly missed.

**They are explicit byte literals and never shift-and-or expressions**, for two reasons. A table that
is *computed* can be computed wrongly in a way its own reader agrees with (10.12's circularity). And
`(uint32_t)channel << 24` shifts into a sign bit for the channel values 128–132 if the value is ever
handled as a signed type — `createdfd.c` carries its own comment about that. A literal cannot.

```
131 BC1_RGB_UNORM   (44 bytes)
2C 00 00 00  00 00 00 00  02 00 28 00  80 01 01 00  03 03 00 00  08 00 00 00
00 00 00 00  00 00 3F 00  00 00 00 00  00 00 00 00  FF FF FF FF

132 BC1_RGB_SRGB    (44 bytes)  — 131 with byte 14: 01 -> 02, and NOTHING ELSE

137 BC3_UNORM       (60 bytes)
3C 00 00 00  00 00 00 00  02 00 38 00  82 01 01 00  03 03 00 00  10 00 00 00
00 00 00 00  00 00 3F 0F  00 00 00 00  00 00 00 00  FF FF FF FF
40 00 3F 00  00 00 00 00  00 00 00 00  FF FF FF FF

138 BC3_SRGB        (60 bytes)  — 137 with byte 14: 01 -> 02 AND byte 31: 0F -> 1F

139 BC4_UNORM       (44 bytes)
2C 00 00 00  00 00 00 00  02 00 28 00  83 01 01 00  03 03 00 00  08 00 00 00
00 00 00 00  00 00 3F 00  00 00 00 00  00 00 00 00  FF FF FF FF

141 BC5_UNORM       (60 bytes)
3C 00 00 00  00 00 00 00  02 00 38 00  84 01 01 00  03 03 00 00  10 00 00 00
00 00 00 00  00 00 3F 00  00 00 00 00  00 00 00 00  FF FF FF FF
40 00 3F 01  00 00 00 00  00 00 00 00  FF FF FF FF

37  R8G8B8A8_UNORM  (92 bytes)
5C 00 00 00  00 00 00 00  02 00 58 00  01 01 01 00  00 00 00 00  04 00 00 00
00 00 00 00  00 00 07 00  00 00 00 00  00 00 00 00  FF 00 00 00
08 00 07 01  00 00 00 00  00 00 00 00  FF 00 00 00
10 00 07 02  00 00 00 00  00 00 00 00  FF 00 00 00
18 00 07 0F  00 00 00 00  00 00 00 00  FF 00 00 00

43  R8G8B8A8_SRGB   (92 bytes)  — 37 with byte 14: 01 -> 02 AND byte 79: 0F -> 1F
```

**THE ALPHA QUALIFIER, AND WHY TWO OF THE THREE sRGB TABLES ARE NOT ONE-BYTE EDITS OF THEIR SIBLINGS.**
This paragraph is the most important prose in this section. `createdfd.c`'s `setChannelFlags` sets
`KHR_DF_SAMPLE_DATATYPE_LINEAR` (`0x10`) on a sample whose channel id equals
`KHR_DF_CHANNEL_RGBSDA_ALPHA` (15) when the suffix is sRGB. `KHR_DF_CHANNEL_BC3_ALPHA` is **also 15**,
and `writeSample` maps a channel-3 request to `KHR_DF_CHANNEL_RGBSDA_ALPHA` before applying the same
rule — so **BC3_SRGB's first sample and R8G8B8A8_SRGB's fourth carry channel byte `1F`, not `0F`**. The
comparison is numeric, not semantic, which is exactly why the library's rule reaches BC3 at all.

KTX2 makes it a **`must`**, not a preference:

> *"If transferFunction is not KHR_DF_TRANSFER_LINEAR or KHR_DF_TRANSFER_UNSPECIFIED and an alpha
> channel exists, KHR_DF_SAMPLE_DATATYPE_LINEAR must be set in the qualifiers field of the alpha
> sample."*

So of the three UNORM/SRGB pairs, exactly **one** differs in a single byte: 131/132, whose only sample
is channel 0 (`KHR_DF_CHANNEL_BC1A_COLOR`) and which the alpha rule cannot reach. 137/138 and 37/43
differ in **two**. BC4 and BC5 have no sRGB sibling at any Vulkan value.

**Do not "simplify" the sRGB tables into byte patches of their siblings.** One of them is; two of them
are not; and the two that are not are precisely the ones an external validator rejects — while our own
parser, which compares against the same table our writer emits, accepts them happily.

### 10.6 Key/value data — three keys, 120 bytes, always

Each record is `4` bytes of `keyAndValueByteLength`, then the NUL-terminated key, then the
NUL-terminated value, then `valuePadding` zeroes to the next 4-byte boundary.

| Key | Value | key+value | Record |
|---|---|---|---|
| `AeroSourceGuid` | 32 lowercase hex characters + NUL | 15 + 33 | 52 |
| `KTXorientation` | `rd` + NUL — right and down, i.e. a **TOP-LEFT origin** | 15 + 3 | 24 |
| `KTXwriter` | `Aero Engine texture cook 1` + NUL | 10 + 27 | 44 |

**`KTX2_KVD_BYTES = 120` is a closed form, not a magic number**, and a `static_assert` recomputes it
from the three records — so a `COOKED_TEXTURE_COOKER_VERSION` bump that lengthens the writer string is a
**build failure** rather than a silently wrong `kvdByteLength` and every offset after it.

**The records are sorted by Unicode code point**, which the specification requires. Every key here is
ASCII, so a byte-wise compare *is* a code-point compare. The writer constructs them in a **deliberately
wrong order** and sorts — otherwise the sort would be load-bearing in a way no test could see.

**`AeroSourceGuid` is written unconditionally, including for the nil GUID** (32 `'0'` characters), so
the file's layout never depends on whether a GUID was supplied.

**The reader tolerates unknown keys, and that does NOT contradict section 9.11's reserved-field
refusal.** A KTX2 key is *named* and *length-prefixed*, so it can genuinely be skipped with every one of
its bytes accounted for; a binary reserved field has no name, no length and no way to be skipped. A
missing or malformed `AeroSourceGuid` yields the **nil** GUID and is not a refusal either: a broken
provenance key is not a corrupt image.

### 10.7 The eight formats

| `vkFormat` | Name | Block | Bytes/block | Alignment | sRGB sibling |
|---|---|---|---|---|---|
| 37 | `R8G8B8A8_UNORM` | 1×1 | 4 | 4 | 43 |
| 43 | `R8G8B8A8_SRGB` | 1×1 | 4 | 4 | — |
| 131 | `BC1_RGB_UNORM_BLOCK` | 4×4 | 8 | 8 | 132 |
| 132 | `BC1_RGB_SRGB_BLOCK` | 4×4 | 8 | 8 | — |
| 137 | `BC3_UNORM_BLOCK` | 4×4 | 16 | 16 | 138 |
| 138 | `BC3_SRGB_BLOCK` | 4×4 | 16 | 16 | — |
| 139 | `BC4_UNORM_BLOCK` | 4×4 | 8 | 8 | **none exists** |
| 141 | `BC5_UNORM_BLOCK` | 4×4 | 16 | 16 | **none exists** |

**133/134 (`BC1_RGBA_UNORM`/`_SRGB`) are deliberately absent**: those are the punch-through-alpha
variants, and this cook's BC1 encoder always emits opaque four-colour blocks. A value in this table is a
promise the encoder must keep.

**There is no `BC4_SRGB` and no `BC5_SRGB` at any Vulkan value** — the enumeration runs 139 `BC4_UNORM`,
140 `BC4_SNORM`, 141 `BC5_UNORM`, 142 `BC5_SNORM` — which is what makes "an sRGB normal map"
**unspellable** rather than merely rejected. The colour space is carried by the format enumerator and
by nothing else: there is no `bool srgb` anywhere in the subsystem, so the invalid combination is not a
state to validate, log about and eventually get wrong.

### 10.8 The mip chain

`levelCount` is either `floor(log2(max(width, height))) + 1` or **1**. There is no partial pyramid: KTX2
permits one and this container refuses it, because a partial chain's only effect is to make a
consumer's sampler configuration depend on the file. `levelCount == 0` is forbidden by the
specification itself for block-compressed formats and is refused for every format here.

**The refusal is the parser's, not merely the cook's**, and the two statuses differ: a count *between*
1 and the full chain is `UnsupportedShape` (nothing is over a cap — 2 is inside 1…4 for an 8×8 image),
while 0 and a count *past* the chain are `CapExceeded`. For a 1×1 image the two accepted answers
coincide, so the round trip of the smallest legal file is unaffected.

Level `p` is filtered **from level `p-1`**, never resampled from level 0.

**The filter is an integer polyphase box**, per axis, and it is the reason an NPOT texture's small mips
do not walk:

| Source extent `S` | Taps | Weights | Denominator | Source indices |
|---|---|---|---|---|
| `S == 1` | 1 | `{1}` | 1 | `{0}` |
| even, `S == 2D` | 2 | `{1, 1}` | 2 | `{2i, 2i+1}` |
| odd, `S == 2D+1` | 3 | `{D-i, D, i+1}` | `2D+1` | `{2i, 2i+1, 2i+2}` |

The odd weights sum to `2D+1` for every `i`, which is what makes the filter energy-preserving; the naive
alternatives (drop the last row/column, or clamp the second tap) shift the image by a fraction of a
texel **per level**, so the shift compounds down the chain. The two axes are combined into **one fused
2D weighted sum with ONE rounding step**, round-half-up — two separable passes would round twice, the
second time over already-rounded values.

**The filter is gamma-correct.** For an `*Srgb` format each colour sample is decoded to linear light,
averaged there, and re-encoded; for a `*Unorm` format the stored values already *are* linear and are
averaged as they stand. **Alpha is averaged as stored in BOTH cases**: alpha is coverage, never a
gamma-encoded colour.

**The two gamma tables are committed literals**, `SRGB_TO_LINEAR[256]` (16-bit fixed point) and the 255
midpoint thresholds of its inverse. The sRGB transfer function is a `pow`, so it is evaluated exactly
**zero** times at runtime; a table generated at startup would put a libm implementation into the output
bytes, which is worse than the FMA hazard the first-party encoders exist to avoid. Three
`static_assert`s hold them: the forward table spans 0…65535 exactly, it is strictly increasing, and the
threshold table **is** the midpoint sequence derived from it — so only one of the two arrays can be
independently wrong.

### 10.9 The block encoders — output-byte decisions, stated normatively

There are **two** encoders, and BC3 and BC5 have none of their own:

- **BC3** = `encodeBc4Block(alpha)` into bytes 0–7, then `encodeBc1Block(rgb)` into bytes 8–15.
- **BC5** = `encodeBc4Block(red)` into bytes 0–7, then `encodeBc4Block(green)` into bytes 8–15.

Both composition **orders** are part of the format: swapping either produces a plausible image rather
than an obviously broken one.

**BC1.** Bounding box of the 16 texels → RGB565 endpoints (round to nearest; no exact half exists, so
the tie rule is moot) → dequantize by **bit replication**, which is what a hardware decoder does → build
the four-colour palette with the format's frozen `(2a+b+1)/3` rounding → assign each texel the index
minimising the weighted squared error with the **frozen weights 3/6/1** → **exactly two** least-squares
refinement iterations, integer, Cramer's rule, keeping the current endpoints when the system is
degenerate → order the endpoints so `c0 > c1` (four-colour mode), remapping every index with `^ 1`,
which is exact → if the quantized endpoints coincide, all indices are zero. Ties take the **lower**
index. Texel `(x, y)`'s 2 bits sit at bit `2 × (4y + x)` of the little-endian `u32` at byte 4. Alpha is
ignored: `VK_FORMAT_BC1_RGB_*` carries none.

**BC4.** `r0 = max`, `r1 = min` (the eight-value mode), the six interpolants
`((7-k)·r0 + k·r1 + 3) / 7` for `k = 1…6`, nearest value with ties taking the **lower** index, and 3
bits per texel at bit `3 × (4y + x)` of the 48-bit little-endian field at byte 2. Equal endpoints make
the block a constant, which index 0 reproduces exactly.

**The iteration count and the error weights are frozen quality decisions, not tunables.** Moving either
is a `COOKED_TEXTURE_COOKER_VERSION` bump. An error-driven stopping rule would be a second determinism
surface — one whose behaviour depends on an epsilon.

**Partial edge blocks CLAMP the sample coordinate; they never zero-fill.** A 5×3 image's second block
column covers columns 4–7, of which 5–7 are replicated copies of column 4. Zero-fill would drag the
block's endpoints toward black and visibly darken the right and bottom edges. The gather is the block
loop's job precisely so the encoders always see sixteen valid texels.

### 10.10 Determinism

The same input cooks to the same bytes across two runs and three toolchains. Section 9.10's six
structural sources carry over unchanged; **two more are new here and are the whole reason the encoders
are first-party**:

7. **No floating point anywhere in the subsystem.** FMA contraction differs between clang on arm64 and
   MSVC under `/fp:precise`, so a float endpoint search can produce different bytes on two of this
   project's three lanes. `stb_dxt.h` — already installed, and providing exactly these four formats —
   finds BC1's principal axis by float power iteration, and that is why it is not used. The argument is
   determinism, not quality.
8. **No runtime table generation.** The gamma tables are committed literals rather than `std::pow` at
   startup, because libm differs between three C libraries.

There is **no order-dependence to close** here: the cook takes one image, not a set of primitives, so
section 9.10's ordering caveat has no analogue.

Determinism *across platforms* is asserted by four committed byte goldens, the cook's own round-trip
cases on all three CI lanes, and the frozen manifest `tests/cooker/determinism.sha256`, which the
`cooker.texture_golden_manifest` case checks in every build configuration on every lane and the
dedicated `cook-determinism` CI job re-checks against the three lanes' actually-produced artifacts —
including a pinned Khronos `ktx validate` over every cooked `.ktx2` (task 3.3.3).

### 10.11 The caps

| Constant | Value | Why |
|---|---|---|
| `MAX_TEXTURE_DIMENSION` | 16384 | per axis. A `static_assert` ties it to the level cap: `16384 == 2^(15-1)` |
| `MAX_TEXTURE_LEVELS` | 15 | `floor(log2(16384)) + 1` — the full chain of the largest legal image |
| `MAX_COOKED_TEXTURE_BYTES` | 512 MiB | a cheap parser early-out **and** a real cook refusal |
| `MAX_TEXTURE_FILE_BYTES` | 64 MiB | the **compressed source file** the editor's adapter will read, matching `MAX_THUMBNAIL_SOURCE_BYTES` rather than `MAX_MODEL_FILE_BYTES`'s 256 MiB. The decoded pixel count is bounded separately and per axis |

The consequence of the third is stated rather than discovered: a 16384² **RGBA8** cook needs 1.07 GB for
level 0 alone and **is refused**. The maximum dimension is reachable for BC1/BC4 (~179 MB with the full
chain) and BC3/BC5 (~358 MB) and not for RGBA8 — deliberately, because the uncompressed path is an
escape hatch for small textures rather than a way to ship a 1 GB artifact.

Unlike section 9's caps, **a texture cap never truncates**: a cook either produces the whole image or
refuses it. There is no "some of the image", which is why the cook's status is binary.

### 10.12 The writer/reader asymmetry, and interop

**Interop is ONE-DIRECTIONAL, and that is a decision rather than a limitation to be fixed later.** Our
files open in any conforming KTX2 reader. Arbitrary third-party KTX2 files do **not** open in ours: a
valid file from another tool may legitimately differ in its DFD (the specification explicitly permits a
sample's `KHR_DF_SAMPLE_DATATYPE_LINEAR` qualifier to differ), carry key/value data we do not write, or
use a `vkFormat` outside our eight. This is a first-party cooked-asset reader, not a general loader. A
general KTX2 **importer** — dragging a third-party `.ktx2` into a project — is a different feature with
a different owner.

**The DFD byte-match is where the reader is deliberately stricter than the specification.** It is also
where the reader is **circular**: it compares the descriptor against the same table the writer emits, so
every test in this repository passes with a wrong table. Only an external validator can break that
circle, which is why `ktx validate` is a mandatory row on this task's validation page and why the two
corrections in 10.5 were derived from `createdfd.c` rather than copied.

Three things the parser deliberately does **not** check:

1. **That levels do not overlap each other, the tables or the key/value data.** Every read goes through
   the bounds-checked `levelBytes(level)`, so an overlap is a wrong *picture*, never a memory error —
   the same reasoning and the same Phase 5 trigger as section 9.12's second residual.
2. **That there are no trailing bytes after the last level.** The writer emits none; the reader
   tolerates them, exactly as the mesh reader tolerates non-zero trailing padding.
3. **The block CONTENTS.** There is no such thing as an invalid BCn block: every 8- or 16-byte pattern
   decodes to something.

Everything it *does* check is a **subtraction** against a known-good size
(`length <= size && offset <= size - length`), never an addition that can wrap, and **nothing is
allocated before the count it is allocating for has been checked against a frozen cap**.

**THE NAMED, UNOWNED GAP: nothing in this tree can upload one of these files.** `rhi::TextureFormat`
carries no block formats, and adding them is a **contract change, not an enumerator addition** —
`rhi::texelBlockSize` is documented as bytes per *texel* and `uploadTexture`'s precondition is
`data.size() == texelBlockSize(format) × mipWidth × mipHeight`, which is not expressible for a
block-compressed format. That belongs to task **3.4.1**, which depends on this one. The deliverable here
is a file, proven as a file.

### 10.13 Error catalog

`parseCookedTexture` never throws, never reads a file and never logs. It returns one of ten statuses
with a human-readable message; the message is empty **iff** the status is `Ok`. The ladder's order is
part of the contract — a file that is wrong in two ways gets the status of the **first** check it fails.

| Status | Cause |
|---|---|
| `TooSmall` | fewer than 80 bytes, or the level index does not fit |
| `CapExceeded` | the buffer is over `MAX_COOKED_TEXTURE_BYTES` (checked **before any field is read**); or a dimension, or `levelCount`, is outside its range — including a `levelCount` that is legal in itself but impossible for the declared dimensions |
| `BadIdentifier` | the first 12 bytes are not the KTX2 identifier |
| `Supercompressed` | `supercompressionScheme != 0`. A **distinct** status, checked **before** `vkFormat`, because a Basis file's `vkFormat` is legitimately `VK_FORMAT_UNDEFINED` and "unsupported format 0" would be the wrong diagnosis |
| `UnsupportedFormat` | `vkFormat` outside the eight, or `typeSize != 1` |
| `UnsupportedShape` | `pixelDepth != 0`, `layerCount != 0`, `faceCount != 1`, or a **partial mip pyramid** (a `levelCount` strictly between 1 and the image's full chain, 10.8) — the message names which. A count that is *over* the chain or zero is `CapExceeded` instead: those are range violations and a partial chain is not, since 2 is inside 1…4 for an 8×8 image |
| `BadTable` | the DFD or key/value region is misplaced, mis-sized or does not tile exactly; a record declares length 0 (the infinite-loop guard) or overruns; or the global-data pair is non-zero with scheme 0 |
| `BadDescriptor` | the DFD does not byte-match the frozen table for the declared `vkFormat` |
| `BadRange` | a level's `byteLength` is wrong for its dimensions, its `uncompressedByteLength` disagrees, its offset is misaligned, or its range leaves the buffer |
| `Ok` | the buffer is a valid v1 container |

### 10.14 Golden fixtures

Four byte-level goldens live in `tests/cooked_texture_golden.hpp` as annotated in-source arrays, each
carrying the exact RGBA8 texels it was cooked from — so every case **re-cooks** that input and compares
the whole file byte for byte. A golden that is only a captured blob proves nothing about the transform
that produced it.

- **Golden A, `COOKED_TEXTURE_GOLDEN_BC1_4X4`, 344 bytes** — 4×4 BC1-sRGB, three levels, nil GUID.
  `80 + 24×3 = 152`, `+44` DFD `= 196`, `+120` KVD `= 316`, aligned to 8 → 4 pad bytes, three 8-byte
  levels at 320/328/336.
- **Golden B, `COOKED_TEXTURE_GOLDEN_RGBA8_1X1`, 320 bytes** — the smallest legal file: 1×1
  `Rgba8Unorm`, one level, and **zero padding**, which is the point of it. `80 + 24 = 104`, `+92 = 196`,
  `+120 = 316`, already 4-aligned, one 4-byte level at 316.
- **Golden C, `COOKED_TEXTURE_GOLDEN_BC5_5X3`, 400 bytes** — 5×3 BC5, odd in **both** axes, three
  levels, a non-nil GUID. The polyphase filter's asymmetric weights and the 16-byte alignment are both
  visible in its bytes.
- **Golden D, `COOKED_TEXTURE_GOLDEN_BC3_SRGB_2X2`, 352 bytes** — 2×2 BC3-sRGB, two levels. It exists
  because none of the other three carries the corrected `1F` alpha-qualifier byte of 10.5, and it also
  pins BC3's alpha-then-colour composition in bytes.

**They are frozen.** A change to any layout, ordering, padding, filter or encoder rule fails them by
construction. If one has to change, the cook changed — and that is a `COOKED_TEXTURE_COOKER_VERSION`
decision, not a test edit.

---

## 11. Material asset v1 (`.aeromat`)

> Enforced in code by `engine/reflect` (`material_format.{hpp,cpp}`, task 3.4.1); the doctest battery
> in `tests/material_format_test.cpp` is its machine-checkable form, and the two worked examples in
> 11.3 are byte-pinned there.

### 11.0 Scope

One material per file, JSON, authored and committed alongside the project's other source assets — the
same medium and the same rules as the scene format in section 2. Section 1 applies in full: the
two-layer strictness split, the canonical form, and **both round-trip guarantees**.

The extension is **`.aeromat`**, not bare `.json`, and it is load-bearing: materials are N-per-project
files identified by type-by-extension, the way `.aeromesh` and `.ktx2` are. Nothing sniffs content.

Consumers, all reading through the one parser: the material sample (task 3.4.1), the inspector (task
3.4.2) and the runtime (Phase 5, from the pak). A material is a *description*; it names its textures
by GUID (section 5's identity system) and resolves nothing itself.

### 11.1 Envelope

Root object. Key order below is also the canonical write order (11.3).

| Key | Kind | Required | Default | Rule |
|---|---|---|---|---|
| `version` | number, integral | yes | — | must equal `1`; validated **first**, before anything structural |
| `name` | string | no | `""` (≡ absent) | informational; never interpreted |
| `baseColorFactor` | array of 4 numbers | no | `[1, 1, 1, 1]` | every component in `[0, 1]`; RGBA, linear |
| `metallicFactor` | number | no | `1` | in `[0, 1]` |
| `roughnessFactor` | number | no | `1` | in `[0, 1]` |
| `emissiveFactor` | array of 3 numbers | no | `[0, 0, 0]` | every component `>= 0`, **unbounded above** (HDR-legal, matching the lights' unclamped precedent) |
| `normalScale` | number | no | `1` | `>= 0`, unbounded above |
| `occlusionStrength` | number | no | `1` | in `[0, 1]` |
| `alphaMode` | string | no | `"opaque"` | `"opaque"` \| `"mask"` \| `"blend"` |
| `alphaCutoff` | number | no | `0.5` | in `[0, 1]`; meaningful only for `"mask"`, stored regardless |
| `doubleSided` | bool | no | `false` | |
| `textures` | object | no | `{}` (≡ absent) | member keys are slot names, member values are slot objects |

Every default is **glTF 2.0's own**, verbatim — so `{"version": 1}` is a legal, fully-defaulted
material. Note that a *rendered* glTF default (metallic 1) looks nothing like a renderer's *fallback*
material; the two answer different questions and neither is defined by the other.

`textures` has exactly five member keys, which are also their canonical order: `baseColor`,
`metallicRoughness`, `normal`, `occlusion`, `emissive`. Each is optional; each value is a slot object.

Slot object. Key order below is also the canonical write order.

| Key | Kind | Required | Default | Rule |
|---|---|---|---|---|
| `guid` | string | **yes** | — | exactly 32 hex digits, any case; **must not be nil** |
| `uvSet` | number, integral | no | `0` | in `[0, 3]` |
| `wrapU` / `wrapV` | string | no | `"repeat"` | `"repeat"` \| `"clamp"` \| `"mirror"` |
| `minFilter` / `magFilter` | string | no | `"linear"` | `"nearest"` \| `"linear"` |
| `mipFilter` | string | no | `"linear"` | `"none"` \| `"nearest"` \| `"linear"` |

**Absence of a texture is spelled by omitting the slot, never by a nil `guid`** — the nil GUID is the
reserved none sentinel everywhere in this document (section 5.2), so a present slot naming it is a
contradiction and is refused.

`uvSet` is stored for fidelity, so that materializing an import is lossless. A v1 consumer honours set
`0` only (the vertex layout carries one UV set) and warns on anything else; the cap of 4 is a small
frozen bound consistent with the cooked mesh container's TexCoord0/1 reality and glTF's practical
range.

Guid case follows section 5's rule unchanged: **readers accept either case, writers always emit
lowercase.** An uppercase `guid` therefore loads and is rewritten lowercase on the next canonical
save; it is not an error, because making `.aeromat` the one format in this document that rejects it
would be a difference with no reason behind it.

### 11.2 Strictness

Section 1's two layers, applied exactly.

**REJECT** — fail-fast, one deterministic first error, nothing partial returned. The error names the
offending key as a dotted path (`textures.normal.wrapU`, `baseColorFactor[2]`).

| Condition | Example |
|---|---|
| root is not an object | `[]`, `7`, `"x"` |
| `version` missing, non-integral, or not `1` | `{"version": 2}`, `{"version": "1"}` |
| wrong kind for any key | `"metallicFactor": "x"`, `"textures": []` |
| wrong length for either factor array | `"baseColorFactor": [1, 1, 1]` |
| unknown token for `alphaMode`, `wrapU`/`wrapV`, `minFilter`/`magFilter`, `mipFilter` | `"alphaMode": "shiny"` |
| present slot with a missing, malformed or nil `guid` | `{}`, `"guid": "0-1-2"`, 32 zeros |
| `uvSet` outside `[0, 3]`, or non-integral | `"uvSet": 4`, `"uvSet": 1.5` |
| a factor outside its stated range | `"metallicFactor": 1.1`, `"normalScale": -1` |
| `null` where a number is required | `"alphaCutoff": null` |
| a number that is not representable as a 32-bit float | `"metallicFactor": 1e999` |

**`null` where a number belongs REJECTs.** That is deliberately stricter than the scene reader's
component-payload tolerance, which maps `null` to NaN and continues (section 2.3): a material factor
has no meaningful "unknown" state, and a NaN roughness is a rendering artefact rather than a missing
value. Stated here so the difference reads as a decision, not an inconsistency.

Tokens are matched **exactly**, never case-folded: `"OPAQUE"` is an unknown token.

**WARN + ignore** — unknown keys, at any of the three levels (root, `textures`, slot). They load, they
are warned about once each in document order, and they are **stripped on the next canonical save**.
That is the additive-evolution path section 1 describes: an older reader keeps loading a newer,
additively-extended material without a version bump.

A **rejected** document emits exactly one error and **zero** warnings — the unknown-key sweep runs only
after the whole document has validated.

Duplicate keys in raw text collapse **last-wins** at the JSON layer, before the material layer sees
them (inherited parser tolerance, exactly as section 2.3 records for scenes). Unlike scenes there is no
hand-built-DOM corner here: the five slots are five named members of the document, so two records of
one slot cannot exist.

### 11.3 Canonical form

Section 1's canonical form (UTF-8, no BOM, LF, pretty 2-space, one trailing newline), plus:

- **Root key order:** `version`, `name`, `baseColorFactor`, `metallicFactor`, `roughnessFactor`,
  `emissiveFactor`, `normalScale`, `occlusionStrength`, `alphaMode`, `alphaCutoff`, `doubleSided`,
  `textures`.
- **Slot order inside `textures`:** `baseColor`, `metallicRoughness`, `normal`, `occlusion`,
  `emissive` — never file order.
- **Slot key order:** `guid`, `uvSet`, `wrapU`, `wrapV`, `minFilter`, `magFilter`, `mipFilter`.
- **Scalars are always emitted**, even at their defaults, so a material file reads as its own
  documentation and two materials diff field for field.
- **Four omission rules, and only four:** `name` is omitted iff empty; each texture slot is omitted iff
  absent; `textures` is omitted iff no slot is bound; a bound slot **never** omits a sub-key — it
  spells its sampler state in full.
- **Numbers** canonicalize per section 2.4 (integral lexemes re-emit exactly; everything else is the
  shortest round-trip). So `1.0` writes as `1` and `1e1` writes as `10`.

A fully-defaulted material, which is what `{"version": 1}` means:

```json
{
  "version": 1,
  "baseColorFactor": [
    1,
    1,
    1,
    1
  ],
  "metallicFactor": 1,
  "roughnessFactor": 1,
  "emissiveFactor": [
    0,
    0,
    0
  ],
  "normalScale": 1,
  "occlusionStrength": 1,
  "alphaMode": "opaque",
  "alphaCutoff": 0.5,
  "doubleSided": false
}
```

One with every key spelled and two slots bound:

```json
{
  "version": 1,
  "name": "brushed steel",
  "baseColorFactor": [
    0.8,
    0.75,
    0.7,
    1
  ],
  "metallicFactor": 0.9,
  "roughnessFactor": 0.35,
  "emissiveFactor": [
    0,
    0,
    2.5
  ],
  "normalScale": 1.5,
  "occlusionStrength": 0.8,
  "alphaMode": "mask",
  "alphaCutoff": 0.25,
  "doubleSided": true,
  "textures": {
    "baseColor": {
      "guid": "0123456789abcdef0123456789abcdef",
      "uvSet": 0,
      "wrapU": "repeat",
      "wrapV": "clamp",
      "minFilter": "linear",
      "magFilter": "nearest",
      "mipFilter": "linear"
    },
    "metallicRoughness": {
      "guid": "fedcba9876543210fedcba9876543210",
      "uvSet": 1,
      "wrapU": "mirror",
      "wrapV": "mirror",
      "minFilter": "nearest",
      "magFilter": "nearest",
      "mipFilter": "none"
    }
  }
}
```

Both round-trip guarantees hold and each is pinned by its own case: canonical text is a byte-stable
fixpoint, and for any successfully-parsed input write → parse → write reproduces the first write's
bytes exactly.

### 11.4 The sampler mapping (normative)

A slot's sampler tokens map to `rhi::SamplerDesc` as follows. The mapping is normative — a consumer
that resolves these differently is wrong, not merely different — and it is **consumer-implemented**:
`engine/reflect` deliberately names no rhi type, so that the JSON layer never couples to the GPU layer
for six lines of switch.

| Field | Token | `rhi::SamplerDesc` |
|---|---|---|
| `wrapU` → `addressU`, `wrapV` → `addressV` | `"repeat"` | `AddressMode::Repeat` |
| | `"clamp"` | `AddressMode::ClampToEdge` |
| | `"mirror"` | `AddressMode::MirroredRepeat` |
| `minFilter` → `minFilter`, `magFilter` → `magFilter` | `"nearest"` | `Filter::Nearest` |
| | `"linear"` | `Filter::Linear` |
| `mipFilter` → `mipmapMode` | `"nearest"` | `MipmapMode::Nearest`, `maxLod` left at the desc default |
| | `"linear"` | `MipmapMode::Linear`, `maxLod` left at the desc default |
| | `"none"` | `MipmapMode::Nearest` **and** `maxLod = 0.0` |

`"none"` is the one row that is not a rename. `rhi::MipmapMode` has no `None`, so "do not use mips" is
expressed as the clamp-to-base idiom: sample the top level only. `addressW` is untouched — v1 materials
reference 2D textures.

### 11.5 What this format deliberately does not carry

- **No colour space, anywhere.** sRGB-ness is a property of the referenced artifact and is carried by
  its own format enumerator (section 10.7); a material cannot re-declare it, and there is no
  combination of keys here that could contradict a cooked file. Stated so that no future revision adds
  an `srgb` key: the right place to change a texture's colour space is the cook.
- **No shader reference.** v1 has one lit shader, so a per-material shader key would name a choice that
  does not exist. It is a version-bump candidate the day a second one does.
- **No texture paths.** Only GUIDs — the resolution step belongs to whoever owns the loaded set (the
  asset database in the editor, the pak in the runtime).
- **No cooked or binary form.** Section 14's bullet names the owner.

### 11.6 Versioning

Section 1's policy verbatim: formats may break without migration until v1.0, and `version` exists so
that post-1.0 migrations are possible without archaeology. `version` must equal `1`; a file declaring
anything else is refused by name, never partially read.

Two worked evolution cases, so the boundary is not re-argued each time:

- **Additive — no bump.** A new *optional* key, at the root or inside a slot, with a default that
  reproduces today's behaviour. Old readers warn once and ignore it; the value is lost on their next
  save, which is exactly the section 1 contract.
- **Bump.** A new *required* key, a removed key, a changed default, a narrowed or widened range, a new
  token in an existing vocabulary, or any change to what an existing key means. Adding a token counts:
  an old reader REJECTs the file rather than ignoring the token, so the change is visible as a version
  difference rather than as a mystery error.

---

## 12. Cooked skeleton container v1 (`.aeroskel`)

> Enforced in code by `engine/assets` (`cooked_skeleton.{hpp,cpp}` = the format and its parser,
> `skeleton_cook.{hpp,cpp}` = the producer, task 3.5.1); the doctest batteries in
> `tests/cooked_skeleton_test.cpp` and `tests/skeleton_cook_test.cpp` are its machine-checkable form,
> and `tests/cooked_skeleton_golden.hpp` holds two byte-level goldens. Produced by
> `aero_cooker skeleton`.

### 12.0 Scope

**One skin's deformation rig, and nothing else.** A `.aeroskel` stores the joints a skinned mesh
binds to: each joint's bind-**local** TRS, its parent, its inverse bind matrix and the palette slot a
vertex's `Joints0` index names. It is a **sibling** of section 9's `.aeromesh`, not a region inside
one, because a skeleton is a property of a *skin* while a cooked mesh is a property of a *model* —
and making it a sibling is what let it ship without bumping `.aeromesh`'s `formatVersion` or churning
a single mesh golden.

**What it does not carry is 12.11's list**, and one omission is worth stating up front: this format
carries **no placement**. It is a rig, not a scene node — where the rig stands in the world is the
consumer's business, exactly as it is for a cooked mesh.

**One deliberate asymmetry with 9.2, and it is a parse requirement rather than a convention: a
`.aeroskel` is NEVER EMPTY.** Both `jointCount` and `paletteJointCount` are ≥ 1, and a buffer
declaring zero of either is refused. Section 9.2's empty file is legal because a model whose every
primitive was dropped is still an asset that must have an artifact; the skeleton cook is per-**skin**,
so a model with no skin produces **no artifact at all** and a CLI error, never an empty one. An empty
skeleton is not a degenerate rig; it is the absence of one.

### 12.1 Conventions

**Section 9.1 applies by reference and unchanged**: little-endian declared rather than native, formed
and read exclusively through the same eight `constexpr` primitives whose endianness is a
`static_assert`; IEEE-754 binary32 floats moved bit for bit through `std::bit_cast`; counts are `u32`
and byte totals are `u64`; `sizeof` is never taken of an on-disk record.

Two things differ from section 9 and are restated here rather than inherited:

- **There is no padding site anywhere in this format.** The header is 64 bytes and a joint record is
  128 (a multiple of 16), so `totalBytes = 64 + 128 × jointCount` **always**, with no gap between any
  two regions and no alignment arithmetic for a reader to reproduce. Section 9.1's 16-alignment rule
  for stored offsets has nothing to apply to: this format stores no offsets at all.
- **The two `COOKED_SKELETON_*_BYTES` constants (64 / 128) are the only sizes**, the same rule as
  section 9.1's four.

The cook performs **zero floating-point arithmetic** (12.6).

### 12.2 The header — 64 bytes at offset 0

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 8 | `char[8]` | `magic` | `AEROSKEL`, ASCII, **no NUL terminator**; compared over all eight bytes |
| 8 | 4 | `u32` | `formatVersion` | must equal `1`; a different value is refused |
| 12 | 4 | `u32` | `cookerVersion` | the producing cooker's version. **Informational** — never gates a parse |
| 16 | 8 | `u64` | `sourceGuid.hi` | the source asset's GUID, high half first |
| 24 | 8 | `u64` | `sourceGuid.lo` | the low half. The nil GUID (both zero) is legal |
| 32 | 4 | `u32` | `reservedFlags` | **must be 0** — a non-zero value is a refusal (12.7) |
| 36 | 4 | `u32` | `jointCount` | total joint records. **≥ 1**, ≤ `MAX_COOKED_SKELETON_JOINTS` |
| 40 | 4 | `u32` | `paletteJointCount` | skin slots. **≥ 1**, ≤ `MAX_COOKED_SKELETON_PALETTE`, and ≤ `jointCount` |
| 44 | 4 | `u32` | `sourceSkinIndex` | the **position** in `ImportedModel::skins` — see below |
| 48 | 8 | `u64` | `totalBytes` | must equal the buffer's own size **and** `64 + 128 × jointCount` |
| 56 | 4 | `u32` | `reserved0` | **must be 0** |
| 60 | 4 | `u32` | `reserved1` | **must be 0** |

**`sourceSkinIndex` is the POSITION in `ImportedModel::skins`, never a `localId`** — the same
discipline section 9.5 states for `sourceMeshIndex`, one table over. One invocation cooks one skin,
chosen by that position, so a two-skin model produces two artifacts and a warning naming the total.

`totalBytes` is **stored and compared, never derived**: the parser checks the stored value against the
buffer's own size *and* against the format's own arithmetic. Deriving it from `jointCount` and
carrying on would make the field decorative, and a file whose header and body disagree is exactly the
file this check exists to refuse.

### 12.3 Joint records — 128 bytes each, packed at offset 64

`jointCount` records, packed, starting immediately after the header. Record *i* begins at
`64 + 128 × i`.

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 4 | `u32` | `parent` | index into this table; `0xFFFFFFFF` = root; otherwise **must be strictly less than this record's own index** (12.4) |
| 4 | 4 | `u32` | `paletteSlot` | `< paletteJointCount`, or `0xFFFFFFFF` = **hierarchy-only**; the non-INVALID slots form a **bijection** onto `[0, paletteJointCount)` |
| 8 | 4 | `u32` | `sourceNodeLocalId` | provenance: the source node's `localId`. The binding key a cooked animation clip (section 13) resolves against |
| 12 | 4 | `u32` | `reserved0` | **must be 0** |
| 16 | 12 | `f32[3]` | `translation` | bind-**local** TRS, x/y/z, bit-copied |
| 28 | 16 | `f32[4]` | `rotation` | quaternion, **x, y, z, w** — glTF's accessor order, which is also `engine::Quat`'s member order |
| 44 | 12 | `f32[3]` | `scale` | x/y/z |
| 56 | 64 | `f32[16]` | `inverseBind` | **column-major**, cell for cell, bit-copied; **identity** for a hierarchy-only record |
| 120 | 8 | `u64` | `reserved2` | **must be 0** |

**The TRS is bind-LOCAL, not a baked global**, and that is the load-bearing representation choice: an
animation clip overwrites translation, rotation and scale **member-wise** — a clip may drive rotation
alone — so a baked global matrix would have to be decomposed before it could be posed, which is float
math this format exists to avoid. Composition is the consumer's one forward pass (12.4).

**A hierarchy-only record** (`paletteSlot` = `0xFFFFFFFF`) is an ancestor that carries a transform but
is bound to no vertex — glTF permits non-joint nodes between and above joints, and a joint's global
transform is the product of **all** its ancestors. Its `inverseBind` is written as identity whatever
the source carried: it is never read against a palette slot, and writing identity keeps the bytes a
function of the rig rather than of whatever scratch the caller happened to pass.

### 12.4 Ordering (normative)

**Records are emitted parents-before-children, with ties broken by ascending `sourceNodeLocalId`.**
Both halves are normative: the first makes the file walkable, the second makes it unique.

The consequence is the point. **The parser enforces topology as a one-line byte-layout property** —
every non-root `parent` must be **strictly less than its own record index** — so:

- a cycle is **unrepresentable** rather than merely detected: there is no arrangement of bytes that
  encodes one and passes;
- a consumer computes global transforms in **one forward pass, with no recursion and no visited set**,
  and `engine/render`'s `computeJointPalette` does exactly that. **Do not add a visited set** — it
  would be dead code guarding an invariant the parser already refused to admit;
- no graph traversal happens at parse time at all.

The producer reaches that order with Kahn's algorithm over sorted vectors, choosing among the ready
set in ascending source `localId` order, and then remaps every parent to its **emission index**. So
the same joints supplied in any input permutation cook to identical bytes, and
`tests/cooked_skeleton_golden.hpp`'s second golden is simultaneously the golden and the
order-independence proof (12.10).

### 12.5 Caps

| Cap | Value | Why |
|---|---|---|
| `MAX_COOKED_SKELETON_JOINTS` | **1024** | total records. Mirrors the importer's own `MAX_JOINTS_PER_SKIN`; closure ancestors are path-bounded, so they cannot push a legal rig past it in practice |
| `MAX_COOKED_SKELETON_PALETTE` | **256** | skin slots. The **format's** headroom, deliberately wider than any renderer's |

**Both are enforced by the writer AND the parser**, and nothing is allocated before the header's
counts have passed them — the same rule section 9.9 states.

**The renderer's own limit is narrower and does not live here.** `engine/render`'s
`MAX_SKINNING_JOINTS` is **85**, derived from a measured 4096-byte per-slot push-uniform ceiling in
the pinned SDL source, and it lives in `skinning.hpp` with its derivation. That separation is
deliberate: **formats outlive renderers**, so a cooked file must not be narrowed by whatever a
particular draw path can bind this year. A rig between 86 and 256 palette slots is a **valid** file
that today's forward renderer refuses to draw with a warning naming the cap — not a file the cook
should have refused to write.

### 12.6 Determinism

The same input cooks to the same bytes across two runs, three toolchains and any permutation of the
caller's own joint list. Section 9.10's structural closures all apply, and one is stronger here:

1. **No struct `memcpy`, no `reinterpret_cast` of a record pointer, no packed-struct pragma.**
2. **No hash container anywhere in `engine/assets`** — grouping, membership and ordering are sorted
   vectors, so there is no iteration order for the output to depend on.
3. **Every reserved field is zero without a single explicit store**, because the output buffer is
   allocated value-initialized.
4. **No timestamp, path, hostname, user name or build id.** The only provenance is `cookerVersion` (a
   compile-time constant) and the caller-supplied `sourceGuid`.
5. **Zero floating-point ARITHMETIC.** Not merely "no arithmetic on the hot path": the cook never
   composes, decomposes, renormalizes, converts or scales anything. Every TRS component and every one
   of the sixteen inverse-bind cells travels `std::bit_cast` bit for bit from its input to its
   `putF32`. Canonicalization, validation and ordering are integer work end to end.
6. **Order-independence**, per 12.4.

**Its one stated limit, and it is UPSTREAM of the cook.** A glTF node that spells `matrix` instead of
TRS is **decomposed at import**, and decomposition is real float math whose cross-lane bit-identity
this project has never had to prove. Both committed skeleton fixtures therefore use **TRS-form nodes
exclusively**, which makes the manifest's skeleton line independent of decomposition by construction.
A matrix-form rig stays legal input whose cooked bytes are deterministic **per machine** — the
cooker's double-cook case proves that much on every lane — with cross-lane identity **unpinned** until
someone commits such a fixture deliberately. That is a stated residual, not an oversight; the fix is a
fixture plus a manifest line, and it belongs to whoever first needs matrix-form rigs to be
cross-lane-byte-stable.

Determinism *across platforms* is asserted by the two committed byte goldens, the cook's own
round-trip cases on all three CI lanes, and the frozen manifest `tests/cooker/determinism.sha256`,
whose `skeleton_golden_manifest` case checks the skeleton line in every build configuration on every
lane and whose `cook-determinism` CI job re-checks it against the three lanes' actually-produced
artifacts.

### 12.7 Versioning and evolution

**Section 9.11's two-field model, verbatim and unchanged:**

- **`formatVersion`** — bumped when an older **reader** can no longer read the file. The parser
  refuses any value it does not equal.
- **`cookerVersion`** — bumped when **the same input now cooks to different bytes**. It is a
  cache-invalidation signal and nothing else; it never gates a parse.

**Reserved space is a BREAKING extension point, not an additive one.** A non-zero `reservedFlags`,
header `reserved0`/`reserved1`, or record `reserved0`/`reserved2` is a **parse refusal**, deliberately
— so **occupying a reserved field requires a `formatVersion` bump**, not merely a `cookerVersion` one,
because every v1 reader will refuse the whole file. That refusal is the *intended* behaviour: it is
what stops a v1 reader silently misreading a v2 file.

Two v1-specific corollaries:

- **Adding a field to a joint record is a `formatVersion` bump even if it fits in the reserved
  space**, by the rule above — and 12.11's list is written with that price in mind.
- **Appending a whole new region past `totalBytes` is not possible**, because `totalBytes` must equal
  the buffer's own size.

### 12.8 The writer/reader asymmetry

The **writer** emits exactly one canonical arrangement: 12.4's order, hierarchy-only IBMs forced to
identity, every reserved field zero. The **reader** is more permissive on everything that is not a
correctness property — it accepts palette slots in **any** order across the records (only the
bijection is required), any `sourceSkinIndex`, any GUID including the nil one, and any
`cookerVersion`. That is deliberate, so a future writer that orders slots differently is not locked
out of a format whose meaningful content it reproduced exactly.

**Like `.aeromesh` and unlike `.ktx2`, this format has no external validator.** Nothing outside this
repository can tell us a `.aeroskel` is well-formed, and our own parser compares against the same
constants our own writer emits — the self-confirmation trap section 10.12 records for the DFD tables.
Three things keep it honest instead, and they are the three to preserve:

1. **The hostile-input parser** (12.9), written to the importer's standard: every range check is a
   subtraction against a known-good size, nothing is reserved before the counts pass their caps, and
   every structural rule is a refusal rather than a repair.
2. **The two frozen byte goldens**, each verified field by field against *these tables* before being
   frozen — not against the code that produced them (12.10).
3. **The determinism manifest**, which turns "the cook is deterministic" into a cross-lane,
   cross-config, cross-time check rather than a claim.

### 12.9 Error catalog

`parseCookedSkeleton` never throws, never reads a file and never logs. It returns one of eight
statuses with a human-readable message; the message is empty **iff** the status is `Ok`, and it names
the offending record index wherever there is one.

| Status | Cause |
|---|---|
| `Ok` | the buffer is a valid v1 container |
| `TooSmall` | fewer than 64 bytes — shorter than the header |
| `BadMagic` | the first eight bytes are not `AEROSKEL` |
| `UnsupportedVersion` | `formatVersion` is not 1 |
| `ReservedNotZero` | `reservedFlags`, a header `reserved0`/`reserved1`, or a record's `reserved0`/`reserved2`, is non-zero |
| `SizeMismatch` | `totalBytes` does not equal the buffer's own size, or does not equal `64 + 128 × jointCount` |
| `CapExceeded` | `jointCount` > 1024, or `paletteJointCount` > 256 |
| `BadHierarchy` | `jointCount` or `paletteJointCount` is 0; `paletteJointCount` > `jointCount`; a `parent` that is not strictly before its own record; a `paletteSlot` ≥ `paletteJointCount`; a slot claimed twice; or a slot claimed by nobody |

**`BadHierarchy` deliberately covers six distinct defects with one status**, because they are one
question — *is this a rig?* — and a consumer's only useful reaction to any of them is identical. The
**message** is what distinguishes them, and that is load-bearing rather than cosmetic:
`paletteJointCount > jointCount` **always** leaves a slot unclaimed too, so no buffer anywhere can
separate that check from the unclaimed-slot check **by status**. Only the wording can, which is why a
test pins the sentence.

### 12.10 Golden fixtures

Two byte-level goldens live in `tests/cooked_skeleton_golden.hpp` as annotated in-source arrays,
shared by `aero_tests` and reachable from the editor's shell battery so there is one copy and no
drift:

- **`COOKED_SKELETON_GOLDEN_MINIMAL`, 320 bytes** — a nil GUID and two joints, a root palette joint
  and its child, every float exactly representable in binary32 so every one is hand-checkable in the
  hex. It pins `totalBytes` 320 = 64 + 128 × 2, and the child's `parent` word reading **0** — the
  parent's *emission index*, not its source `localId`.
- **`COOKED_SKELETON_GOLDEN_CLOSURE`, 448 bytes** — a real GUID in both header halves, and three
  joints: a **hierarchy-only** root over two sibling palette joints. It is the only artifact in this
  project that pins three properties at once: the hierarchy-only record's IBM written as **identity**
  regardless of the absurd matrix its input carried; 12.4's emitted order; and palette slots that
  **diverge from record order** (record 1 holds slot 1, record 2 holds slot 0), so a consumer writing
  the palette in record order produces a visibly wrong rig rather than a coincidentally right one. The
  cook test supplies these same three joints in **reverse** order and requires the same bytes, which
  makes the array the order-independence proof as well as the golden.

**They are frozen, and the way they were made is part of the rule.** Each was produced by a real cook
and then verified **field by field against this section's own tables** — header word by header word,
record by record, including the parent remap, the slots, every TRS component, every inverse-bind cell
and both reserved regions — *before* being frozen. They are not "the bytes the code happens to produce
today". A change to any layout rule, offset, ordering rule or padding rule fails them by construction;
if a golden has to change, the **format** changed, and that is a `formatVersion` decision, not a test
edit.

### 12.11 What this format deliberately does not carry

- **No joint names.** A name is display and retargeting metadata, and v1's consumers bind by
  `paletteSlot` and resolve by `sourceNodeLocalId` — neither needs a string, and a string table is the
  only variable-length region this format would have. **Reversal condition, stated so it does not have
  to be rediscovered:** the first consumer that needs display names in a UI, or name-based
  retargeting between rigs, bumps `formatVersion` and adds the table. That is cheap pre-1.0
  (docs/04:51) and it is the honest price; smuggling names into the reserved space is the same bump
  wearing a disguise (12.7).
- **No per-joint bounds.** A joint's influence volume is derivable from the mesh that binds to it, and
  this format deliberately does not know its meshes (below). A skinned bounding volume that actually
  tracks a pose is a renderer concern with a per-frame answer, not a cooked constant.
- **No mesh reference of any kind.** The skeleton does not know which mesh or which submesh binds to
  it; **the binding is the consumer's**, and the consumer is whoever loaded both artifacts. Two cooks
  of one source asset legitimately share a `sourceGuid`, which is what ties an `.aeromesh` and an
  `.aeroskel` together without either file naming the other.
- **No clip or animation data of any kind** — no channels, no keyframes, no sampler, no clip list.
  Section 13 specifies cooked animation clips (`.aeroanim`), which reference this format's joints by
  `sourceNodeLocalId` and carry their own version field.
- **No placement, no scene node, no instancing metadata.** Which entity wears this rig, and how many
  do, is scene data. That is the same line section 9.0's named node-hierarchy gap sits on.

---

## 13. Cooked animation clip container v1 (`.aeroanim`)

> Enforced in code by `engine/assets` (`cooked_animation.{hpp,cpp}` = the format and its parser,
> `animation_cook.{hpp,cpp}` = the producer, task 3.5.2); the doctest batteries in
> `tests/cooked_animation_test.cpp` and `tests/animation_cook_test.cpp` are its machine-checkable
> form, and `tests/cooked_animation_golden.hpp` holds two byte-level goldens. Produced by
> `aero_cooker animation`.

### 13.0 Scope

**One clip's motion, and nothing else.** A `.aeroanim` stores a flat list of animation channels: each
one names a source node, one of the three glTF TRS properties, one of the three glTF interpolation
modes, and a slice of keyframe times and values. It is a **sibling** of section 12's `.aeroskel` and
section 9's `.aeromesh`, not a region inside either — a clip is a property of a *motion*, a rig is a
property of a *skin*, and one rig has many clips. Neither file names the other.

**The binding to a skeleton is the consumer's**, resolved through section 12.3's
`sourceNodeLocalId`: a channel's `targetNodeLocalId` and a joint record's `sourceNodeLocalId` are the
same kind of value, so a consumer matches them at load and gets a per-channel joint index. Nothing in
this format knows which rig it drives, and a channel that matches no record is a **normal** outcome —
glTF clips routinely animate camera and mesh nodes alongside joints.

**What it does not carry is 13.11's list**, and two omissions are worth stating up front. This format
carries **no rig, no mesh, no material and no placement** — it is motion, not a scene. And it carries
**no clip name**: the file name is the identity for a one-clip file, exactly as section 12.11 states
for joint names.

**Values are in the importer's own output units.** `ImportSettings::scale` is applied by all four
importers in exactly three places — root node translations, mesh positions and inverse-bind
translation columns — and to **no animation channel anywhere**, so a translation channel's keys are
unscaled whatever the import scale was. That is a **recorded, unowned gap**, not a property to rely
on: the full finding, including why the scale scheme is already incoherent for a multi-joint skinned
hierarchy at `scale ≠ 1`, lives in `docs/10-engineering-log.md`'s 3.5.2 entry, and `aero_cooker
animation` deliberately offers no `--scale` flag rather than offering one that would change no byte.

**One deliberate asymmetry with 9.2, inherited from 12.0 and enforced at parse rather than by
convention: a `.aeroanim` is NEVER EMPTY.** `channelCount`, `keyCount`, `valueCount` and every
channel's own `keyCount` are all ≥ 1, and a buffer declaring zero of any of them is refused. Section
9.2's empty mesh file is legal because a model whose every primitive was dropped is still an asset
that must have an artifact; the animation cook is per-**clip**, so a clip whose every channel was
dropped produces **no artifact at all** and a CLI error. A clip with nothing left is not a degenerate
animation; it is the absence of one.

### 13.1 Conventions

**Section 9.1 applies by reference and unchanged**: little-endian declared rather than native, formed
and read exclusively through the same eight `constexpr` primitives whose endianness is a
`static_assert`; IEEE-754 binary32 floats moved bit for bit through `std::bit_cast`; counts are `u32`
and byte totals are `u64`; `sizeof` is never taken of an on-disk record.

Two things are restated here rather than inherited:

- **There is exactly ONE padding site in the whole format**, and it sits between the times region and
  the values region. It is zero-filled, **0 to 12 bytes** wide, and present **iff**
  `keyCount % 4 != 0`. Its width is `cookedAnimationTimesPadding(keyCount)`, a function that exists in
  exactly one place so the writer and the parser cannot disagree about it, and **the parser checks
  the site rather than re-deriving around it** — the `.ktx2` `mipPadding` shape (10.4): one site,
  stated, and verified. The header is 80 bytes and a channel record is 32, both multiples of 16, so
  the channel table both starts and ends 16-aligned and no other gap exists anywhere.
- **The two `COOKED_ANIMATION_*_BYTES` constants (80 / 32) are the only sizes**, the same rule
  section 9.1 states for its four and 12.1 for its two.

The cook performs **zero floating-point arithmetic**, with one stated exception: the `durationSeconds`
fold (13.7).

### 13.2 The header — 80 bytes at offset 0

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 8 | `char[8]` | `magic` | `AEROANIM`, ASCII, **no NUL terminator**; compared over all eight bytes |
| 8 | 4 | `u32` | `formatVersion` | must equal `1`; a different value is refused |
| 12 | 4 | `u32` | `cookerVersion` | the producing cooker's version. **Informational** — never gates a parse |
| 16 | 8 | `u64` | `sourceGuid.hi` | the source asset's GUID, high half first |
| 24 | 8 | `u64` | `sourceGuid.lo` | the low half. The nil GUID (both zero) is legal |
| 32 | 4 | `u32` | `reservedFlags` | **must be 0** — a non-zero value is a refusal (13.9) |
| 36 | 4 | `u32` | `channelCount` | channel records. **≥ 1**, ≤ `MAX_COOKED_ANIMATION_CHANNELS` |
| 40 | 4 | `u32` | `keyCount` | the **times region's** size in keys. **≥ 1**, ≤ `MAX_COOKED_ANIMATION_KEYS` |
| 44 | 4 | `u32` | `valueCount` | the **values region's** size in 16-byte values. **≥ 1**, ≤ `MAX_COOKED_ANIMATION_VALUES` |
| 48 | 4 | `u32` | `sourceAnimationIndex` | the **position** in `ImportedModel::animations` — see below |
| 52 | 4 | `f32` | `durationSeconds` | the largest last-key time across the channels (13.7) |
| 56 | 8 | `u64` | `timesDataOffset` | **stored**, and must equal `80 + 32 × channelCount`; a multiple of 16 |
| 64 | 8 | `u64` | `valuesDataOffset` | **stored**, and must equal `timesDataOffset + 4 × keyCount + padding`; a multiple of 16 |
| 72 | 8 | `u64` | `totalBytes` | must equal the buffer's own size **and** `valuesDataOffset + 16 × valueCount` |

**`sourceAnimationIndex` is the POSITION in `ImportedModel::animations`, never a `localId`** — the
same discipline section 9.5 states for `sourceMeshIndex` and 12.2 for `sourceSkinIndex`, a third table
over. One invocation cooks one clip, chosen by that position, so a three-clip model produces three
artifacts and a warning naming the total.

**`durationSeconds` is the largest last-key time**, folded with `std::max` from `0.0f` in **emission**
order (13.7). It is bit-for-bit what the importer computes for `ImportedAnimation::duration`, and it
is the one number in this file that is not simply copied.

**Both region offsets are STORED rather than derived**, and the reason is the `indexDataOffset`
precedent one format over: every other region in this file states its own position, so deriving one
would be the odd case out. They are then *checked* against the format's own arithmetic (13.9), which
is what makes the field meaningful rather than decorative.

**`totalBytes` is stored and compared, never derived**, against the buffer's own size *and* against
`valuesDataOffset + 16 × valueCount`. A file whose header and body disagree is exactly the file these
two checks exist to refuse.

### 13.3 Channel records — 32 bytes each, packed at offset 80

`channelCount` records, packed, starting immediately after the header. Record *i* begins at
`80 + 32 × i`.

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 4 | `u32` | `targetNodeLocalId` | the source node's `localId`, matched by the consumer against section 12.3's `sourceNodeLocalId`. **Never a joint index and never a position** |
| 4 | 2 | `u16` | `path` | 13.6's `CookedAnimationPath` code; an unknown code is a **refusal** |
| 6 | 2 | `u16` | `interpolation` | 13.6's `CookedAnimationInterpolation` code; an unknown code is a **refusal** |
| 8 | 4 | `u32` | `keyCount` | this channel's keys. **≥ 1** |
| 12 | 4 | `u32` | `firstKey` | this channel's first key, as an index **in keys** into the times region |
| 16 | 4 | `u32` | `firstValue` | this channel's first value, as an index **in values** into the values region |
| 20 | 4 | `u32` | `valueCount` | must equal `keyCount × ` the mode's values-per-key (13.5) |
| 24 | 8 | `u64` | `reserved0` | **must be 0** |

**`targetNodeLocalId` is written through unconverted, and that is load-bearing.** It is a position for
glTF, a raw ufbx `typed_id` for FBX and a walk-assigned id for Assimp — the same value
`.aeroskel` stores as `sourceNodeLocalId`. Mapping it to a position on the way in would make every FBX
clip bind to the wrong joints, silently.

**`firstKey` and `firstValue` are STORED rather than derived, and both are validated** — the same
discipline section 9.5 applies to `firstIndex`. The consequence is stated rather than left implicit:
**a writer that shares one key slice between two channels, or overlaps two slices, is legal input to
this reader**, even though v1's writer never emits one. The header's `keyCount` is therefore the
**region's** size and **not necessarily the sum of the channels' key counts**; no cross-channel total
is checked, and none should be. That is 13.9's asymmetry, deliberately.

Each channel's slices are validated by **subtraction against the region's own count**, never by an
addition that can wrap: `firstKey ≤ keyCount` and `keyCount − firstKey ≥ channel.keyCount`, and the
`firstValue` twin against `valueCount`.

### 13.4 The times region

`keyCount` IEEE-754 binary32 values, 4 bytes each, packed, beginning at `timesDataOffset`. A channel's
own times are the `channel.keyCount` entries starting at `channel.firstKey`.

Times are **clip-local seconds**. Within a channel the cook requires them to be **strictly
increasing** and refuses anything else; the **parser deliberately does not re-check that** (13.10),
so a hand-built or hostile file may present a non-monotonic slice.

The region ends at `timesDataOffset + 4 × keyCount`, and the format's single padding site (13.1) runs
from there to `valuesDataOffset`.

### 13.5 The values region

`valueCount` values, **16 bytes each**, packed, beginning at `valuesDataOffset`. Each value is four
binary32 components in `x, y, z, w` order. A channel's own values are the `channel.valueCount` entries
starting at `channel.firstValue`.

**What the four components mean, per path:**

| `path` | Components | `w` |
|---|---|---|
| `Translation` | `x, y, z` | **always 0**, whatever the caller supplied |
| `Rotation` | `x, y, z, w` — glTF's accessor order, which is also `engine::Quat`'s member order | the quaternion's real part |
| `Scale` | `x, y, z` | **always 0**, whatever the caller supplied |

Writing a stored constant for the two three-component paths is a **selection, not arithmetic**: it
keeps the bytes a function of the motion rather than of whatever scratch the caller happened to pass.

**Values per key, by interpolation mode:**

| `interpolation` | Values per key | Per-keyframe order |
|---|---|---|
| `Linear` | 1 | the property value |
| `Step` | 1 | the property value |
| `CubicSpline` | **3** | `inTangent`, `value`, `outTangent` — glTF section 3.6.1's order |

So for a `CubicSpline` channel, key *k*'s **property value** is at `firstValue + 3k + 1`, its in-tangent
at `3k` and its out-tangent at `3k + 2`. That multiplier exists in exactly one place in the code
(`cookedAnimationValuesPerKey`), shared by the writer, the parser, the sampler and the caps, so the
four cannot disagree.

**The uniform 16-byte stride is a stated trade with a stated reversal condition.** It costs a
documented **25 %** on the two three-component paths, and it buys a values region that is 16-aligned by
construction with no per-channel arithmetic, a `firstValue` that is an index rather than a computed
byte offset, and a cook that is a pure copy. A v2 that packs by path is a `formatVersion` bump and
belongs to whoever first measures clip size as a problem — not to whoever first notices the waste.

### 13.6 The frozen enums

Both are `u16` on the wire. **The width is the format's, not a size choice.**

| `path` code | Meaning |
|---|---|
| 0 | `Translation` |
| 1 | `Rotation` |
| 2 | `Scale` |

| `interpolation` code | Meaning |
|---|---|
| 0 | `Linear` |
| 1 | `Step` |
| 2 | `CubicSpline` |

**Both tables are deliberately independent of the editor enums they mirror** (`editor::AnimationPath`
and `editor::AnimationInterpolation`), which live in a layer `engine/assets` may never include. The
correspondence is asserted in the **editor** test tier, the one place both are visible — the section
9.6 `CookedVertexSemantic` precedent. **An unknown code is a parse refusal, never a
reinterpretation**, and because both enums have a fixed underlying type every `u16` is a value of the
type, so **both halves validate**: the cook checks the code it was handed, not only the parser.

**There is deliberately no `Weights` code**, and adding one later is additive rather than breaking
(a new code is a `formatVersion` bump by 13.9's own rule, and shipping a code nothing produces is a
lie no `switch` can catch — 3.2.1's D12, one layer down). Morph-target weights are 13.11's list.

### 13.7 Ordering and determinism (normative)

**Channels are emitted in ascending `(targetNodeLocalId, path)` order**, with the path ordered by
13.6's code (`Translation` < `Rotation` < `Scale`). The key is **total**, so the same channels supplied
in any input permutation cook to identical bytes.

**A duplicate `(targetNodeLocalId, path)` pair is a cook REFUSAL**, not a tie to be broken: glTF
section 3.6.1 makes it a MUST NOT, and the ambiguity is *which* motion is the truth. The producer
reaches the order with a sort over a vector of packed `u64` keys — never a hash container — so there
is no iteration order for the output to depend on.

Section 9.10's structural closures all apply:

1. **No struct `memcpy`, no `reinterpret_cast` of a record pointer, no packed-struct pragma.**
2. **No hash container anywhere in `engine/assets`.**
3. **Every reserved field and the whole padding site are zero without a single explicit store**,
   because the output buffer is allocated value-initialized.
4. **No timestamp, path, hostname, user name or build id.** The only provenance is `cookerVersion` (a
   compile-time constant) and the caller-supplied `sourceGuid`.
5. **Zero floating-point ARITHMETIC**, with exactly one stated exception. Every time and every value
   component travels `std::bit_cast` bit for bit from its input to its `putF32`; validation, ordering
   and canonicalization are integer work end to end. The exception is `durationSeconds`, which is
   `std::max` **accumulator-first**, in **emission** order, from `0.0f`. Emission order rather than
   input order because the result is written into the **header**, and an input-order fold would make a
   shuffled input produce different header bytes — the identical trap section 9.10 records for the
   model box. From `0.0f` rather than `−inf` so a clip with only negative times yields duration 0
   rather than a negative duration a playback clock would have to defend against.
6. **The sort runs BEFORE the caps.** The rule exists so a shuffled input can never produce a
   different file, and keeping that order makes it true by construction rather than by argument.

**Section 12.6's upstream limit applies verbatim**: a glTF node spelling `matrix` instead of TRS is
decomposed at import, and decomposition is real float math whose cross-lane bit-identity this project
has never had to prove. **All three committed manifest arms use TRS-form fixtures**, so the manifest's
animation lines are independent of decomposition by construction.

Determinism *across platforms* is asserted by the two committed byte goldens, the cook's own
round-trip cases on all three CI lanes, and the frozen manifest `tests/cooker/determinism.sha256`,
whose `animation_golden_manifest` case checks its three lines in every build configuration on every
lane and whose `cook-determinism` CI job re-checks them against the three lanes' actually-produced
artifacts.

**SAMPLING IS NOT PART OF THIS CONTRACT.** `engine/render`'s `sampleAnimation` uses `sin`, `acos` and
`sqrt` through `slerp` and a normalization; libm differs between three C libraries, so **no cross-lane
claim is made about a sampled pose, and a sampled pose must never enter the determinism manifest.**
The bytes on disk are deterministic; what a renderer computes from them is not, and that boundary is
deliberate.

### 13.8 Caps

| Cap | Value | Why |
|---|---|---|
| `MAX_COOKED_ANIMATION_CHANNELS` | **4096** | one channel per path per joint at 12.5's 1024-record cap is 3072; the headroom is for channels targeting non-joint nodes, which glTF clips routinely carry |
| `MAX_COOKED_ANIMATION_KEYS` | **2 000 000** | mirrors the importer's own `MAX_ANIMATION_KEYS_PER_MODEL`, so this cook is never narrower than the importer that feeds it |
| `MAX_COOKED_ANIMATION_VALUES` | **6 000 000** | the key cap times **the** cubic multiplier, `static_assert`ed rather than written as a second literal |
| `MAX_COOKED_ANIMATION_BYTES` | **104 131 164** (~99.3 MiB) | **derived** from the three above plus the two record sizes, so it cannot drift |

**All are enforced by the writer AND the parser, and nothing is allocated before the header's three
counts have passed them** — the same rule sections 9.9 and 12.5 state. The value cap is tested before
the key cap, deliberately: a value total is at most three times a key total, so testing keys first
would make the value arm unreachable from any input, and an unreachable cap is one nothing can prove
is wired up at all.

### 13.9 The writer/reader asymmetry

The **writer** emits exactly one canonical arrangement: 13.7's channel order, `w` forced to 0 on
Translation and Scale, contiguous non-overlapping key and value slices in channel order, every
reserved field and the whole padding site zero.

The **reader** is more permissive on everything that is not a correctness property. It accepts any
channel order, **shared or overlapping key and value slices**, any `sourceAnimationIndex`, any GUID
including the nil one, any `cookerVersion`, and a `durationSeconds` that disagrees with the largest
last-key time. That is deliberate, so a future writer that arranges a legal file differently is not
locked out of a format whose meaningful content it reproduced exactly.

**It is exact, however, on the two region offsets and the padding site**, and that is the one place
this format is stricter than its two siblings. The format has exactly **one** legal layout, both
counts are capped before the arithmetic runs, so the expected offsets are computable and total — and
**equality is the only check that can see a mispositioned padding site at all**. It subsumes
"unaligned" and "wrongly sized" as well. This is compatible with the permissiveness above, which is
about `firstKey`/`firstValue` sharing and about fields the reader does not police; it was never about
where a region begins.

**Reserved space is a BREAKING extension point, not an additive one.** A non-zero `reservedFlags` or
record `reserved0`, or a non-zero byte anywhere in the padding site, is a **parse refusal** —
deliberately — so **occupying a reserved field requires a `formatVersion` bump**, not merely a
`cookerVersion` one, because every v1 reader will refuse the whole file. Adding a `path` or
`interpolation` code is the same, for the same reason. Section 12.7's two corollaries apply verbatim:
a new channel-record field is a `formatVersion` bump even where it fits, and appending a whole new
region past `totalBytes` is impossible because `totalBytes` must equal the buffer's own size.

**Like `.aeromesh` and `.aeroskel`, and unlike `.ktx2`, this format has no external validator.**
Nothing outside this repository can tell us a `.aeroanim` is well-formed, and our own parser compares
against the same constants our own writer emits — the self-confirmation trap section 10.12 records
for the DFD tables. Three things keep it honest instead, and they are the three to preserve: **the
hostile-input parser** (13.10), **the two frozen byte goldens** verified field by field against
*these* tables (13.12), and **the manifest's three arms**, one per interpolation mode.

### 13.10 Error catalog

`parseCookedAnimation` never throws, never reads a file and never logs. It returns one of nine
statuses with a human-readable message; the message is empty **iff** the status is `Ok`, and it names
the offending channel index wherever there is one.

| Status | Cause |
|---|---|
| `Ok` | the buffer is a valid v1 container |
| `TooSmall` | fewer than 80 bytes — shorter than the header |
| `BadMagic` | the first eight bytes are not `AEROANIM` |
| `UnsupportedVersion` | `formatVersion` is not 1 |
| `ReservedNotZero` | `reservedFlags`, a record's `reserved0`, or **any byte of the padding site**, is non-zero |
| `SizeMismatch` | `totalBytes` does not equal the buffer's own size, or does not equal `valuesDataOffset + 16 × valueCount` |
| `CapExceeded` | `channelCount`, `keyCount` or `valueCount` is over 13.8's cap |
| `BadTable` | `channelCount`, `keyCount`, `valueCount` or a channel's `keyCount` is 0; an unknown `path` or `interpolation` code; or `valueCount != keyCount ×` the mode's values-per-key |
| `BadRange` | a region offset, the padding site's position, or a channel's key or value slice reaching outside its region |

**`BadRange` distinguishes four offset defects by MESSAGE rather than by status**, and the wording is
load-bearing rather than cosmetic, because all four are one question — *is this this format's single
legal layout?*: the times region offset is not 16-aligned; the times region does not begin immediately
after the channel table; the values region offset is not 16-aligned; and the gap between the two
regions is not this format's single padding site.

**Two deliberate NON-checks, each stated here rather than discovered later:**

1. **A channel's times being strictly increasing is not re-checked at parse.** It is O(`keyCount`) on
   up to two million entries on every load, and the cook already refuses it. The consequence is
   bounded: the sampler's search is over a slice whose length the parser validated, so the worst
   outcome of a non-monotonic file is **an arbitrary in-range key — a wrong picture, never a read out
   of bounds**. Unlike section 9's index residual, that argument is **airtight here and stays
   airtight**: nothing uploads keys or times to a GPU, and nothing ever will. (Section 9's equivalent
   sentence went false at task 3.5.1, the moment `createMesh` began uploading the index region
   verbatim; this one has no such consumer by construction.) The sampler additionally clamps its
   interpolation parameter into `[0, 1]`, so a non-monotonic slice cannot turn an interpolator into
   an extrapolator.
2. **`w == 0` on Translation and Scale values is not re-checked at parse**, for the same O(n) reason.
   Nothing reads it.

The trigger for tightening the first is the same Phase 5 opt-in `parse…Strict` the mesh residual
names — chosen by the caller, never forced on every load.

### 13.11 What this format deliberately does not carry

- **No clip name.** Section 12.11's rule verbatim: the file name is the identity for a one-clip file,
  and a string table would be this format's only variable-length region beyond its two bulk ones.
  **Reversal condition:** a multi-clip container, which is `.pak` work.
- **No skeleton, mesh or material reference of any kind.** The clip does not know which rig it drives;
  **the binding is the consumer's**, resolved through 12.3's `sourceNodeLocalId`. Two cooks of one
  source asset legitimately share a `sourceGuid`, which is what ties an `.aeromesh`, an `.aeroskel`
  and a `.aeroanim` together without any of the three naming the others.
- **No morph-target weights**, and therefore no `Weights` path code (13.6). The importers already skip
  a `weights` channel with a warning; the first task with a morph consumer adds the code, and adding
  one is additive rather than a repair.
- **No events, markers, or looping metadata.** **Looping is playback state and it lives on
  `engine::AnimationPlayer`**, together with speed, the current time and whether the clip is playing.
  A `loop` flag in the file would be a second owner for a question two entities playing the same clip
  can legitimately answer differently. Animation *events* belong to the v2 animation graph.
- **No compression, quantization, sparse key storage or per-path value packing.** All four are one
  `formatVersion` bump and they travel as a **bundle, never alone** — the same posture section 9's
  `UShort4` note takes one format over.

### 13.12 Golden fixtures

Two byte-level goldens live in `tests/cooked_animation_golden.hpp` as annotated in-source arrays:

- **`COOKED_ANIMATION_GOLDEN_MINIMAL`, 160 bytes** — one `Linear` `Rotation` channel on node 5, two
  keys and two values, a nil GUID and `sourceAnimationIndex` 0. `timesDataOffset` 112, 8 bytes of
  times, **8 bytes of padding**, `valuesDataOffset` 128, 32 bytes of values. It is the smallest legal
  file that still exercises a padding site.
- **`COOKED_ANIMATION_GOLDEN_MIXED`, 384 bytes** — three channels, a real GUID in both header halves
  and `sourceAnimationIndex` 2, so the header's hi/lo emit order and the index field both have a
  witness. `timesDataOffset` 176, 28 bytes of times over 7 keys, **4 bytes of padding**,
  `valuesDataOffset` 208, 176 bytes of values over 11 values.

**The mixed golden's composition is part of the fixture's contract, not an incidental choice.** Two of
its three channels target the **same node** with different paths, and they are supplied to the cook in
an order that is neither the input order nor a node-only sort's order. So the array is simultaneously
the order-independence proof *and* **the only artifact that can see the `path` half of the sort key
disappear** — with three distinct nodes, dropping `path` from the key produces the identical emitted
order and the defect is invisible.

**They are frozen, and the way they were made is part of the rule.** Each was produced by a real cook
and then verified **field by field against this section's own tables** — header word by header word,
record by record, both regions, the padding site and every reserved field — *before* being frozen.
They are not "the bytes the code happens to produce today". A change to any layout rule, offset,
ordering rule or padding rule fails them by construction; if a golden has to change, the **format**
changed, and that is a `formatVersion` decision, not a test edit.

---

## 14. Cooked audio clip container v1 (`.aerowave`)

> Enforced in code by `engine/assets` (`cooked_audio.{hpp,cpp}` = the format and its parser,
> `audio_cook.{hpp,cpp}` = the producer, task 3.7.1); the doctest batteries in
> `tests/cooked_audio_test.cpp` and `tests/audio_cook_test.cpp` are its machine-checkable form, and
> `tests/audio_clip_test.cpp` proves the loader end to end. Produced by `aero_cooker audio`; consumed
> by `engine::audio::loadAudioClip`.

### 14.0 Scope

**One sound's samples, and nothing else.** A `.aerowave` stores a 64-byte header and one bulk region
of signed 16-bit little-endian interleaved PCM. It is a **sibling** of section 9's `.aeromesh`,
section 12's `.aeroskel` and section 13's `.aeroanim`, not a region inside any of them, and it is the
simplest of the four by a wide margin: no record table, no code tables, no second bulk region.

**`formatVersion == 1` MEANS signed 16-bit interleaved PCM.** There is no format code in the header,
no `--format` flag on the cooker and no AUTO rule, for the same reason there is no `MeshCookSettings`
and no `TextureCookSettings`: a one-value enum is a shape that invites a second value, and the second
would arrive without the cross-lane byte anchor the first one has (14.10). **Adding f32 later is a
`formatVersion` bump**, and that is the honest cost of the choice rather than an oversight.

**A 24-bit or 32-bit-float source is quantized to s16, and that is the format's declared precision,
not a defect.** The cook emits **no warning** for it. A warning that fires on the correct, intended
behaviour of the only sample format v1 has is noise, and the field it would occupy exists for
something that is actually wrong.

**"Wave" names the SIGNAL, not the WAV file format. A `.aerowave` is NOT a RIFF file** — it shares no
byte with one, carries no `RIFF`/`WAVE`/`fmt `/`data` chunk and cannot be opened by anything that
reads WAV. The name is the same shortening `.aeromesh` and `.aeroanim` use, and this is the one
confusion it can cause, so it is stated rather than left to be discovered.

**The file carries no duration and no source index**, and both omissions are decisions.

- **No `durationSeconds`.** Unlike section 13.2's, an audio clip's duration is *exactly*
  `frameCount / sampleRate`. Storing it would create a field that can disagree with its own inputs in
  a file a hostile or hand-edited producer controls, and the parser would then have to decide which
  one wins. It is derived by one function instead (14.4).
- **No `sourceAudioIndex`.** Sections 9.5, 12.2 and 13.2 all carry a position into an
  `ImportedModel` sub-array because one model file yields many meshes, skins or clips. An audio
  source file is **one** sound; there is no array to index into, so there is no field.

**One deliberate asymmetry with 9.2, inherited from 12.0 and 13.0 and enforced at parse rather than by
convention: a `.aerowave` is NEVER EMPTY.** `sampleRate` ≥ 8000, `channels` ≥ 1 and `frameCount` ≥ 1,
and a buffer declaring less of any of them is refused. Section 9.2's empty mesh file is legal because
a model whose every primitive was dropped is still an asset that must have an artifact; the audio cook
is per-**file**, so a source that decodes to zero frames produces **no artifact at all** and a CLI
error. A clip with no samples is not a degenerate sound; it is the absence of one.

### 14.1 The header — 64 bytes at offset 0

| Offset | Size | Type | Field | Meaning |
|---|---|---|---|---|
| 0 | 8 | `char[8]` | `magic` | `AEROWAVE`, ASCII, **no NUL terminator**; compared over all eight bytes |
| 8 | 4 | `u32` | `formatVersion` | must equal `1`; a different value is refused |
| 12 | 4 | `u32` | `cookerVersion` | the producing cooker's version. **Informational** — never gates a parse (14.6) |
| 16 | 8 | `u64` | `sourceGuid.hi` | the source asset's GUID, high half first — the same offset sections 9, 12 and 13 use |
| 24 | 8 | `u64` | `sourceGuid.lo` | the low half. The nil GUID (both zero) is legal and deterministic |
| 32 | 4 | `u32` | `sampleRate` | frames per second. **∈ [8000, 384000], inclusive at both ends** |
| 36 | 4 | `u32` | `channels` | interleaved channel count. **≥ 1**, ≤ `MAX_COOKED_AUDIO_CHANNELS` |
| 40 | 4 | `u32` | `frameCount` | frames, **not** samples. **≥ 1**, ≤ `MAX_COOKED_AUDIO_FRAMES` |
| 44 | 4 | `u32` | `reservedFlags` | **must be 0** — a non-zero value is a refusal (14.5) |
| 48 | 8 | `u64` | `sampleDataOffset` | **stored**, and must equal `64` **exactly** in v1 (14.5) |
| 56 | 8 | `u64` | `totalBytes` | must equal the buffer's own size **and** `64 + 2 × channels × frameCount` |

**`COOKED_AUDIO_HEADER_BYTES` (64) is the only size.** `sizeof` is never taken of an on-disk record
anywhere in this subsystem, because a struct's size is a compiler's opinion and a format's is not.
The offsets above are mirrored **once** in code, in `cooked_audio.hpp`'s public `detail` namespace,
because this format's writer and its parser are two translation units and an anonymous namespace
cannot be shared across them; a second copy of these eleven numbers is exactly the disguise a
swapped-offset defect wears.

**64 is a multiple of 16**, so the sample region starts 16-aligned and is therefore trivially
2-aligned for an `s16`. **That does not license a typed span over it** — every read goes through
`getU16`, for the reason section 13.5 states: a file's region carries no alignment guarantee this
program's types satisfy, and a typed span would need a `reinterpret_cast`.

**The caps, and where each number comes from.** All five are enforced by **both** the writer and the
parser, and the writer checks them **before** it sizes its buffer, so an over-long input costs no
allocation.

| Constant | Value | Where it comes from |
|---|---|---|
| `MIN_COOKED_AUDIO_SAMPLE_RATE` | 8000 | miniaudio's own `ma_standard_sample_rate_min` (`ma_standard_sample_rate_8000`) |
| `MAX_COOKED_AUDIO_SAMPLE_RATE` | 384000 | miniaudio's own `ma_standard_sample_rate_max` |
| `MAX_COOKED_AUDIO_CHANNELS` | 8 | 7.1 surround, the widest layout this engine will place |
| `MAX_COOKED_AUDIO_FRAMES` | 28 800 000 | 10 minutes at 48 kHz |
| `MAX_COOKED_AUDIO_SAMPLES` | 57 600 000 | **derived**, `2 × MAX_COOKED_AUDIO_FRAMES` — stereo at the full length |
| `MAX_COOKED_AUDIO_BYTES` | 115 200 064 | **derived**, `64 + 2 × MAX_COOKED_AUDIO_SAMPLES` (~109.9 MiB) |

**The two rate bounds are miniaudio's, taken rather than invented**, so a file this engine refuses is
a file no device this engine can open would have accepted anyway.

**The SAMPLE cap is the binding one for multi-channel, by construction and on purpose.** 8-channel
audio caps at 7 200 000 frames — 2 min 30 s at 48 kHz — rather than at 28 800 000, because the thing
worth bounding is **resident bytes**, not seconds. A consumer reading only `MAX_COOKED_AUDIO_FRAMES`
will predict the wrong refusal for anything above stereo.

### 14.2 The sample region

One bulk region, starting at `sampleDataOffset` (= 64) and running to the end of the file. Its length
is `2 × channels × frameCount` bytes, exactly, with nothing after it.

**Frame-major interleaving is NORMATIVE: frame *f*, channel *c* is at sample index
`f × channels + c`.** Each sample is a signed 16-bit little-endian integer. **There is no planar
layout and no flag that could select one** — a second layout would need a producer, a consumer and a
byte anchor, and v1 has one of each for one layout.

**Channel order is the source's**, unexamined and unreordered. There is no channel-map field in the
header, and the decoders are given no channel map (`ma_decoder`'s `pChannelMap` is left empty, its
documented default), so no remap can occur anywhere in the pipeline. What a 4- or 8-channel clip's
channels *mean* is a playback question, not a container question, and it belongs to whichever task
first places a multi-channel source in a world.

### 14.3 Conventions, and the zero-padding contract

Section 9.1's conventions apply **by reference and unchanged**: little-endian throughout, every field
assembled and read through the eight `put*`/`get*` primitives in `cooked_mesh.hpp`, whose endianness
is a `static_assert`, into a zero-initialized output buffer. Two restatements matter here.

**THERE ARE ZERO PADDING SITES IN THIS FORMAT, and that is a contract rather than an accident.**
Section 13.1 spends a paragraph on `.aeroanim`'s single padding site because that format has two bulk
regions. This one has **one bulk region and it is last**, so `totalBytes == 64 + 2 × channels ×
frameCount` **exactly**, with no rounding term anywhere. There is no padding function to write, no
padding byte to zero and no padding site for a parser to check. A future region added after the
samples would introduce the first one, and that is a `formatVersion` bump (14.6).

**The cook performs zero floating-point arithmetic — with no exception**, unlike section 13.7's
`durationSeconds` fold. The decoders emit `s16`; the cook validates integers and calls `putU16`.
That is a **stronger** property than `.aeromesh` or `.aeroanim` have, both of which move float data
bit for bit, and it is closer to INV-T4's texture rule. **The claim's scope is
`cooked_audio.{hpp,cpp}` and `audio_cook.{hpp,cpp}`**, which is exactly the scope that is true —
`engine/assets` as a whole contains floating point and always did (`mesh_cook.cpp` includes
`<cmath>`, because mesh vertex data *is* float data). The one float-returning function in the
container's own header is `cookedAudioDurationSeconds`, a **reader-side** convenience that never
touches a byte.

### 14.4 Duration

**Derived, never stored, by exactly one function**: `cookedAudioDurationSeconds(sampleRate,
frameCount)` returns `frameCount / sampleRate` as a `float`. It is spelled once for the container, the
cook, the loader and every future consumer, so no two callers can disagree.

It is **total**: a zero `sampleRate` — which `parseCookedAudio` refuses and this function does not —
answers `0.0f` rather than dividing.

### 14.5 The writer/reader asymmetry

The parser is **exact** on `sampleDataOffset` and on **both** `totalBytes` identities, unlike its
permissiveness elsewhere, for section 13.9's stated reason: this format has exactly one legal layout,
and equality is the only check that can see a mispositioned region at all.

- `sampleDataOffset` must be **exactly 64**. Anything else is `BadRange`, including a larger value
  that would still leave room.
- `totalBytes` must equal the buffer's own size **and** `64 + 2 × channels × frameCount`. These are
  two independent identities and both are checked: a buffer can agree with a self-consistent header
  that describes the wrong number of frames, and a header can describe the right number of frames in
  a truncated buffer. Either alone is `SizeMismatch`.
- `reservedFlags` is a **refusal**, never an ignore. Occupying it is a `formatVersion` bump (14.6).

Everything is read to the importer's hostile-input standard, because at Phase 5 this reads bytes out
of a `.pak` that may have been shipped, patched, truncated by a failed download, or crafted:
**every range check is a subtraction against the known-good size, never an addition that can wrap**,
and nothing is reserved before the header's counts have passed their caps. Nothing is reserved here at
all, in fact — the region is a span, never a copy, which is the whole promise of this format and, at
up to 115 MB, the promise that matters most in this subsystem.

### 14.6 Versioning and evolution

Section 9.11's rules apply by reference.

- **`formatVersion` gates a parse; `cookerVersion` never does.** `cookerVersion` means *"the same
  input now cooks to different bytes"* and nothing else — it is what turns a red determinism-manifest
  case into a decision rather than a mystery.
- **Occupying `reservedFlags` is a `formatVersion` bump**, because the parser refuses non-zero. That
  is deliberate: a v1 reader handed a v1 file with a flag set would otherwise silently ignore
  something a producer thought it had said.
- **An f32 or compressed sample format is a `formatVersion` bump. So are loop points. Bundle them;
  never ship either alone.** A version bump costs a golden regeneration and a manifest churn, and
  spending that twice for two changes that were both foreseeable is the avoidable half of the cost.
- **Adding a second bulk region introduces this format's first padding site** (14.3), and the
  alignment rule and its parser check both have to arrive with it.

### 14.7 Determinism (normative)

**The cook is deterministic on every input.** It is integer-only, and it contains no timestamp, no
path, no hostname and no build id. Given the same `AudioCookInput` it emits the same bytes on every
platform, in every configuration, at every point in time.

**What is not claimable is the DECODE.**

- **wav and flac are decoded by integer decoders (dr_wav, dr_flac) and ARE claimed cross-lane.** Both
  enter `tests/cooker/determinism.sha256`, and the cross-lane comparison in CI covers them.
- **mp3 and ogg run floating-point transforms** — dr_mp3's IMDCT and stb_vorbis's — **through code
  paths that differ by SIMD availability and by FMA contraction policy. NO CROSS-LANE CLAIM IS MADE
  ABOUT EITHER, AND NEITHER MAY EVER ENTER THE MANIFEST.**

This is a direct application of section 13.7 and it is as normative as that one. The refusal is
**measured rather than asserted**: `cooker.audio_lossy_digests` prints both digests to stdout on every
lane on every push, and the three-lane reading is recorded in `docs/10-engineering-log.md`. **Whatever
that reading says, the two formats stay out of the frozen manifest** — agreement today, at one vcpkg
baseline and three pinned compilers, is a *fact*, not a *contract*, and
`.claude/rules/cooked-assets.md` says a red manifest means "the same input now cooks to different
bytes", a sentence that has to stay true. That case must never assert a digest value, so that nobody
can "finish" it by pasting the hashes in.

### 14.8 Error catalog

`CookedAudioStatus`, nine values, and the condition each one names.

| Status | Condition |
|---|---|
| `Ok` | parsed; `message` is empty and `audio` is meaningful |
| `TooSmall` | the buffer is shorter than the 64-byte header |
| `BadMagic` | the first eight bytes are not `AEROWAVE` — including a one-byte difference in the last byte |
| `UnsupportedVersion` | `formatVersion != 1` |
| `ReservedNotZero` | `reservedFlags != 0` — a refusal, never an ignore (14.5) |
| `SizeMismatch` | `totalBytes` disagrees with the buffer's size, **or** with `64 + 2 × channels × frameCount` |
| `CapExceeded` | `channels`, `frameCount` or the derived sample count is over its cap (14.1) |
| `BadTable` | a zero `channels` or `frameCount`, or a `sampleRate` outside `[8000, 384000]` |
| `BadRange` | `sampleDataOffset` is not exactly 64 |

**Every refusal message names the offending value AND its bound** wherever there is one, and
`message` is empty **iff** the status is `Ok`. The label function is `cookedAudioStatusLabel` and its
`switch` has **no `default:`**, so a future enumerator is a `-Wswitch` failure on the Linux lane
rather than a silent fallthrough.

### 14.9 What this format deliberately does not carry

- **No loop points.** WAV's `smpl` chunk and Vorbis's `LOOPSTART`/`LOOPLENGTH` comments both exist,
  both are readable, and both are **ignored**. Reading them means claiming to support them, and there
  is no looping API yet to honour them with. A `formatVersion` bump when there is (14.6).
- **No clip name.** The file name is the identity, section 12.11's rule a second time.
- **No resample, downmix, normalize, gain, DC removal, fade or silence trim — and no setting for any
  of them.** The cook moves the decoder's samples; it does not process them.
- **No f32 and no compression** (14.0, 14.6).
- **No cue points, markers, regions, BPM or key.**
- **No metadata of any kind** — no artist, title, comment or copyright field. The `.meta` sidecar is
  where an asset's editor-side metadata lives, and it is not this file.
- **No channel map** (14.2), and **no duration or source index** (14.0).

### 14.10 Golden fixtures, and the external anchor

`tests/fixtures/audio/` holds one source signal, four encodings and two goldens, all committed, so no
CI lane and no other machine needs ffmpeg. `tests/fixtures/audio/README.md` records the exact
commands, every measured number and the SHA-256 of each file.

- **`tone.aerowave`** — 16 064 bytes, `64 + 2 × 1 × 8000`. Cooked once by the real `aero_cooker`
  binary and **frozen**. It is what `engine::audio::loadAudioClip` is proven against end to end.
- **`tone.s16le.pcm`** — 16 000 bytes, ffmpeg's own decode of `tone.wav`, raw interleaved s16 LE with
  no container. **THE EXTERNAL ANCHOR.**

**The anchor is the thing that makes this format different from the other three.** `.aerowave` is
first-party, so no third-party validator will ever open one — but **its sample region is not
first-party at all**: raw interleaved s16 LE is the most widely implemented byte layout in audio. The
wav cook's and the flac cook's sample regions are asserted **byte-identical** to ffmpeg's decode, so
`dr_wav` and `dr_flac` are checked against `libavcodec` rather than against this project's own parser.
That is genuine cross-implementation agreement, and it is the answer to the sharpest sentence task
3.3.3 recorded about `.aeromesh` — *"no texture line has an equivalent tie."*

**If it ever reddens, that is a FINDING and the anchor is doing its job**: `dr_wav` or `dr_flac` has
changed behaviour. The resolution is to understand the difference and record it — **never to
regenerate the golden from our own output.**

**`tone.mp3` and `tone.ogg` have no byte golden, by design** (14.7). Their tests assert sample rate,
channel count, a frame count within a stated tolerance and a peak amplitude in the right
neighbourhood — never a digest. **`tone.ogg` is the one fixture here that is not mono**: the
available encoder refuses anything but stereo, which turns out to be the set's only source whose
decode can witness a channel-order defect at all, since with one channel frame-major and channel-major
are the same byte order.

## 15. Script transpile record v1

> Enforced in code by `editor/src/esbuild_tool.cpp` (`parseScriptRecord` / `writeScriptRecordText` /
> `scriptRecordFresh`, task 4.3.1); `tests/editor/esbuild_tool_test.cpp` is its machine-checkable form, and
> `tests/editor/script_transpiler_test.cpp` exercises it end to end through `ScriptTranspiler`.

### 15.1 Nature

Derived, machine-local, disposable. A TypeScript project (§4.2) has one record per script, at
`<projectRoot>/Library/Scripts/<guid>.json`, beside the two files the record vouches for: `<guid>.js` and
`<guid>.js.map`. `<guid>` is the script's asset GUID (§5.2), so a moved or renamed script keeps its artifacts. Never
committed, never merged, never compared across machines. **Its strictness policy follows §7's:** a wrong `version`, a
missing key, a key of the wrong kind or unparseable text is a **miss** (the script is transpiled again) and never a
repair. Losing it costs one esbuild run, not an identity. The script's `.meta` and the asset cache entry for a `.ts`
(`importer` identity `("", 0)`, §6) are untouched.

esbuild writes its output to `<projectRoot>/Library/ScriptStaging/<guid>.js`, `.js.map`, `.meta.json` and `.log`. Only
a run that exits 0, whose metafile parses, whose inputs are all accepted (§15.5) and whose two outputs read back is
published, in this order: the map, the JS, then the record. The record lands last, and it is the only thing that makes
the trio fresh, so a publish interrupted at any point is transpiled again at the next scan.

### 15.2 Envelope

Nine root keys, in this exact order on save.

| Key | Kind | Required | Rule |
|---|---|---|---|
| `version` | number, integral | yes | must equal `1`; validated first |
| `status` | string | yes | `"ok"` or `"failed"` |
| `script` | string | yes | project-relative path of the `.ts`; **informational** |
| `esbuildVersion` | string | yes | the pinned version, `"0.28.2"`; **informational** |
| `esbuildBinary` | string | yes | the content hash of the binary that ran, as `formatContentHash` writes it |
| `flags` | string | yes | the fingerprint of the fixed command-line flags, written the same way |
| `inputs` | array | yes | objects `{ "path", "hash" }`, sorted by `path`, unique; `path` is project-relative and `/`-separated, `hash` is a content-hash string or `null` (the scan had no usable hash for it, so it is never fresh) |
| `sourceSet` | string | yes | a `failed` record: the fingerprint of every asset path in the scan, written the same way; an `ok` record: `""` |
| `diagnostics` | array | yes | objects `{ "severity", "file", "line", "column", "text" }`, exactly the lines the failure printed; empty on an `ok` record and never empty on a `failed` one. `severity` is `"error"` or `"warning"`; `line` and `column` are 1-based, and 0 with an empty `file` when the message has no location (a refused input's has none); never compared, but printed again at every pass (§15.3) |

Unknown extra keys are ignored. A diagnostic with an unknown `severity`, or a `line` or `column` that is not a
non-negative integer fitting 32 bits, is a miss; so is an input without a string `path`, or one whose `hash` is neither
`null` nor a hash string. A `failed` record with an empty `diagnostics` is a miss too. At most 64 diagnostics are
stored, and a failing run is recorded only when its log was read whole and held 1 to 64 of them (§15.4).

An `ok` record's `inputs` are the files esbuild's metafile lists. esbuild writes no metafile on an error run, so a
`failed` record's `inputs` are the script plus every diagnostic location under the assets root, and its `sourceSet`
makes creating a missing file retry it.

### 15.3 Identity vs content: what is COMPARED

A record is fresh when all of these hold, and stale otherwise:

| Field | Compared |
|---|---|
| `flags` | always |
| `esbuildBinary` | only when the current binary's hash is known |
| `inputs` | always: non-empty, containing the script's own path; every `hash` present and equal to the scan's current hash for that path |
| `sourceSet` | on a `failed` record only |
| `status` | read, never compared: a fresh `failed` record keeps its script failed without running esbuild; the script counts among the pass's failed, and its `diagnostics` are printed again, as the failure printed them, before the pass's summary |
| `script`, `esbuildVersion`, `diagnostics` | **never** |

For an `ok` record the driver also requires `<guid>.js` and `<guid>.js.map` to exist, so a deleted artifact is
transpiled again.

**The binary is identified by content, not by `--version`.** Learning a version means running the binary, and an
unchanged project must start no esbuild process. So the record stores the binary's content hash, computed once per
session, and any change of binary invalidates every record. When the binary cannot be hashed (it is missing), nothing
is compared on that field: a project whose scripts are all fresh opens silently, and the first stale script reports the
missing binary.

**Input hashes come from the asset scan, never from re-reading the file.** A run learns its inputs only when it ends;
hashing them from disk then would record a save made during the run as the new hash while the JavaScript holds the old
bytes, and nothing would ever run it again. A scan that completes during a run makes that script run again.

**An import spelled in another case than its file is never fresh on a case-insensitive file system.** esbuild 0.28.2
resolves `./Util` to `util.ts` on APFS with a `different-path-case` warning, and its metafile lists the import's
spelling, `Util.ts`, which the asset scan does not hold. The record stores that input with a `null` hash, so the script
is transpiled again, and warns again, at every scan until the import's case matches the file's (docs/08 R29). Measured
on macOS; unmeasured on Windows.

### 15.4 Canonicalization

Written by `writeTextFileAtomic` only. Pretty, 2-space indent, key order as in §15.2, exactly one trailing `\n`, so a
re-write of unchanged data is byte-identical. A tool failure (a missing binary, a spawn failure, a run past the 30 s
limit, a staging directory that cannot be prepared) says nothing about the script and writes no record: the script stays
stale and the next scan retries it. Neither does a failing run that cannot name every file it depends on: one whose log
is empty, holds no diagnostic, holds more than 64, or is larger than 256 KiB and so is not read. It runs again at the
next scan and prints the same lines again.

### 15.5 Which inputs are accepted

An input is a project-relative path. It is refused, and the script fails with no publish, when it is outside the assets
root, has a `node_modules` segment (a bare import resolved from a package), or is under `Library/`. The same project at
two absolute locations produces byte-identical `.js` and `.js.map`. A `.ts` file whose own project-relative path has a
`node_modules` segment is not a script: it is never transpiled, recorded or counted, and no line names it.

### 15.6 Machine-local, derived, disposable, never committed

`Library/` is `.gitignore`d (§4.10) and excluded from the asset scan and the file watcher, so the records and
artifacts are invisible to both walks and cannot start a rescan loop. A re-run overwrites the same
paths, so the directory holds one trio per script, forever, with **no deletion anywhere**: a script removed from the
project leaves its trio behind.

## 16. Cooked script container v1 (`.aeroscript`)

> Enforced in code by `engine/assets` (`cooked_script.{hpp,cpp}` = the format, its parser and its writer, task
> 4.3.2); `tests/cooked_script_test.cpp` is its machine-checkable form. Produced by `aero_cooker script`; read by
> `engine/script`'s module loader.

### 16.0 Scope

One ES module's compiled bytecode behind an 80-byte header. It is the tree's fifth first-party binary format and the
first whose payload belongs to a third party: `engine/assets` frames, hashes and returns the payload and never looks
inside it. It is written by `aero_cooker script` and read by the module loader in `engine/script`. **It is trusted
input:** the container detects accidents (a truncated copy, a flipped byte), not attacks, because the backend's bytecode
reader is documented as unsafe on hostile input (`quickjs.h:1224-1226`). The loader's checks defend against damage and
not against a hostile writer: a module nested in a payload under a name other than atom #0 is listed by the reader under
that name, and a later import of the name links it without the loader (docs/08 R32).

### 16.1 The header -- 80 bytes at offset 0

Little-endian, no padding site, the payload last. `COOKED_SCRIPT_HEADER_BYTES` and `cooked_script_detail::H_*` in
`cooked_script.hpp` are the only sizes and offsets in code; `sizeof` is never taken of an on-disk record.

| Offset | Size | Type | Field | Rule |
|---|---|---|---|---|
| 0 | 8 | bytes | `magic` | `00 41 45 52 4F 53 43 52` (a NUL, then `AEROSCR`), compared over all eight |
| 8 | 4 | `u32` | `formatVersion` | must be 1 |
| 12 | 4 | `u32` | `cookerVersion` | informational; never gates a parse |
| 16 | 8 | `u64` | `sourceGuid.hi` | the GUID, high half first (sections 9, 12-14) |
| 24 | 8 | `u64` | `sourceGuid.lo` | nil is legal |
| 32 | 4 | `u32` | `backendRelease` | stored, not judged by the container (the loader compares) |
| 36 | 4 | `u32` | `bytecodeVersion` | stored, not judged by the container |
| 40 | 4 | `u32` | `stripFlags` | only bits in `COOKED_SCRIPT_KNOWN_STRIP_FLAGS` (bit 0: function source text stripped) |
| 44 | 4 | `u32` | `reservedFlags` | must be 0 |
| 48 | 8 | `u64` | `payloadBytes` | at least 1, and exactly the buffer size minus 80 |
| 56 | 8 | `u64` | `payloadHash.hi` | `hashBytes(payload)` (MurmurHash3 x64_128, seed 0), high half first |
| 64 | 8 | `u64` | `payloadHash.lo` | |
| 72 | 8 | `u64` | `reserved` | must be 0 |
| 80 | n | bytes | `payload` | the backend's bytecode, opaque to `engine/assets` |

There is no payload cap. The VM refuses a file larger than its heap limit before reading it, and the loader reads a
payload only with 64 KiB + 48 x its size free in the heap (`docs/08` R31): about 1.3 MiB in a fresh default VM. A
format cap would bound nothing those do not.

### 16.2 The payload

quickjs-ng bytecode version 26, written with `BYTECODE | STRIP_SOURCE`. Its head: a `u8` version, a `u32` checksum of
bytes 5 to the end, a LEB128 atom count, then per atom a type byte (0, then a `u32` predefined atom; 1 to 3, then a
LEB128 `len << 1 | wide` and the characters). Atom #0 is the module name, always the cook's placeholder
`res://?cooked`. The payload is native-endian, which every target is (little).

### 16.3 The load-time rename

Normative: the loader replaces atom #0 with the name it would give the module's JavaScript, re-writes the atom's length
word minimally, and recomputes the backend checksum. It refuses anything whose atom #0 is not exactly the placeholder.

### 16.4 The backend checksum's gap, and why the payload hash exists

The backend's checksum routine sums whole 32-bit words while more than four bytes remain, then handles a remainder of
three, two or one byte and has no arm for four. When the checksummed length is a multiple of four, the last word never
enters the sum, so a change to the payload's last four bytes passes the backend's own check. The renamer reproduces the
gap exactly (a rename of such a payload must still satisfy the backend), and the container's payload hash is the only
accident detector for those four bytes: it is necessary, not redundant.

### 16.5 Refusals

The parser checks, in this order, and stops at the first failure:

| Status | Condition | Message |
|---|---|---|
| `TooSmall` | the buffer is shorter than 80 bytes | `the buffer is {n} bytes, shorter than the 80-byte header` |
| `BadMagic` | the first eight bytes are not the magic | `the buffer does not begin with the cooked script magic (a NUL, then AEROSCR)` |
| `UnsupportedVersion` | `formatVersion` is not 1 | `cooked script format version {v} (this build reads version 1)` |
| `ReservedNotZero` | `reservedFlags`, then `reserved`, is not zero | `the header's reserved flags field is not zero` / `the header's reserved field at offset 72 is not zero` |
| `UnknownFlags` | `stripFlags` holds a bit outside bit 0 | `the header's strip flags 0x{v:x} hold a bit this build does not know (known: 0x1)` |
| `EmptyPayload` | `payloadBytes` is zero | `the header declares an empty payload` |
| `SizeMismatch` | `payloadBytes` is not the buffer size minus 80 (compared by subtraction, never `80 + payloadBytes`) | `the header declares a {p}-byte payload but {n} bytes follow the header` |
| `HashMismatch` | the payload does not hash to the header's value | `the payload's hash does not match the header's (the file is damaged)` |

The hash runs last, so a damaged or foreign header never costs a pass over its payload. The writer refuses an empty
payload and unknown strip bits, with the parser's messages, before sizing its buffer; its output always parses.
The loader's own refusals (a release or bytecode version that is not the build's, the version byte, the bypass value, a
checksum mismatch, a name that is not the placeholder) are each a load error raised before the backend reads a byte.
One more is decided after the read, because only the read shows it: a payload that is well-formed but holds a value
that is not a module (`its payload is not a module`). The reader lists every module it meets at any depth, and
unlists only the one in progress when it fails, so a read that started retires the key whatever its outcome (not a
module, a failed read, or a module), and a module nested in that payload under the name of atom #0 can no longer be
imported on either arm.

### 16.6 Versioning and evolution

Section 9.11's rules apply by reference. `formatVersion` gates a parse and `cookerVersion` never does. A port bump
that changes the bytes is a `COOKED_SCRIPT_COOKER_VERSION` bump with the determinism manifest regenerated, and a
`bytecodeVersion` or `backendRelease` change makes every older container refuse to load. Occupying either reserved field
is a `formatVersion` bump, because the parser refuses non-zero.

### 16.7 Determinism (normative)

The cook's bytes are a cross-lane contract: the same source, GUID and backend release give the same container on every
platform and configuration. Two lines of `tests/cooker/determinism.sha256` pin it: `script-hello.aeroscript` (nil GUID,
the minimal module) and `script-features.aeroscript` (a real GUID, and the richest bundle the tree commits: floats,
BigInt, regexps, Unicode and a default-exported class). Both checked by `cooker.script_golden_manifest` on every lane
and configuration. They carry quickjs-ng's own bytecode, so a port bump that changes those bytes is a
`COOKED_SCRIPT_COOKER_VERSION` bump with the manifest regenerated in the same commit.

### 16.8 What it does not carry

Function source text (stripped), a source map, `STRIP_DEBUG` output, and imports: a module's specifiers stay in its
bytecode and resolve at load exactly as they would in its JavaScript.

## 17. Prefab asset v1 (`.aeroprefab`)

> Task 4.4.4. Code: `engine/scene`'s `engine::Prefab` (`prefab.hpp`, `prefab.cpp`), the editor's `savePrefabFile`
> (`prefab_asset.cpp`) and the read behind `engine.spawn(path, ...)` (`engine/script/src/script_api_prefab.cpp`);
> the batteries are `tests/scene_prefab_test.cpp`, `tests/script_prefab_test.cpp` and
> `tests/editor/prefab_asset_test.cpp`.

### 17.1 Scope

A `.aeroprefab` file is a **scene v1 document** (section 2) in every byte: the same envelope, the same canonical
form (section 1 and 2.4), the same reader and writer (`scene_serialize`'s `loadSceneText` and `saveWorldText`), the
same tolerance policy (an unknown envelope key, an unknown payload key and an unresolvable component name are each
a WARN, and the name is skipped, section 1 and 2.6) and the same version policy (section 3). It adds exactly one rule, 17.2.

The extension tells the asset browser what the file means (a prefab kind, its own tile and its drag action) and
tells nobody else anything: **a loader never sniffs it**. Handed a `.scene.json` that happens to hold one root, the
prefab reader accepts it, and handed a `.aeroprefab` with two roots it refuses, whatever either is called. The file
is text, as `.aeromat` is, until cooked scenes exist (17.6).

### 17.2 The one-root rule

Exactly one entity has no `parent`. A loader refuses a document with no root and a document with several roots,
with the message `a prefab has exactly one root` (the script path prefixes the path it was given, the editor
prefixes nothing). An empty `entities` array is the zero-root case. The scene stage's own errors (section 2.6)
come first, so a cyclic or unresolved `parent` is reported as the scene error it is.

`parent` is forward-legal here as it is in a scene (2.2), so the root need not be first in the array. The editor's
writer does emit it first: a prefab is captured into a fresh `World`, whose entities are created root first and in
preorder, and a save lists entities in that order, so file ids run `1..N` in preorder. That is the writer's habit,
not a rule a reader may rely on.

### 17.3 What the writer stores

**Save as Prefab** (the Hierarchy row's context menu) captures the whole selection when the row is part of it, and
the row alone otherwise, each with its descendants. Only the topmost entities count as roots: a selected descendant
of a selected entity is saved once, under its ancestor.

- **One selected root.** The file's root is a copy of that entity. Its stored `position` is the literal zero, so a
  spawn lands the prefab where it was told to, not where the original stood. Its `rotation` and `scale` are the
  original's local values, unchanged.
- **Several selected roots.** The writer adds a wrapper entity as the file's root: a `Transform` at the identity,
  named like the file (the file's stem), with each selected root as its child. Each child's stored `position` is its
  **world** position minus the mean of the selected roots' finite world positions, so the group is centred on the
  wrapper and keeps its layout. A child's `rotation` and `scale` are its local values, unchanged. A root whose world
  position is NaN or infinite on any axis is not refused: it takes no part in the mean and stores the literal zero,
  as one selected root does. A root whose offset does not fit a float still counts toward the mean and stores the
  literal zero. With no finite root the mean is zero.
- **Everything below a root** is copied as it is: names, the parent/child order, and every component's payload.
  Asset references in a payload stay the GUIDs they are (17.5).
- A saved root with no `Transform` is stored without one and has no position to write.

The saved root's `position` is therefore **a stored offset, not a scene position**; it means "relative to wherever the
placement puts this", and 17.4 is how it is used.

The file name is the first root's name plus `.aeroprefab` (and the wrapper of several roots is named after the file's stem). A
name the asset-name rules refuse, or an empty one, falls back to `Prefab`; a name that is taken in the folder gets
`-2`, `-3`, ... up to 64 attempts, compared case-insensitively. A write never overwrites a file.

### 17.4 What an instance is

An instance is a **flat copy**: new entities, one per entity of the file, with the same names, the same hierarchy
and a copy of every component. It keeps **no link back** to the file or to its sibling instances, so editing the
file later changes nothing already spawned, and editing an instance changes nothing in the file. A component whose
type the destination `World` has not registered is skipped with one WARN per type per copy.

The placement is a `Transform` P (position, rotation, scale; the identity when none is given), and the instance's
root, with stored transform S, becomes:

```
position = P.position + normalize(P.rotation) * (P.scale * S.position)     // scale componentwise
rotation = normalize(P.rotation) * S.rotation
scale    = P.scale * S.scale                                               // componentwise
```

`normalize` is the identity quaternion for a rotation with no length, so a zero quaternion places the prefab
unrotated instead of collapsing it; a NaN stays NaN. An identity placement leaves S exactly as stored. The stored
rotation is the file's value and is not normalized. Descendants keep their local transforms, so they follow the root.

A non-uniform placement scale over a rotated stored root is the one case where this is not the matrix product
`P * S`: a `Transform` is translation, rotation and scale and cannot hold the shear (`Transform`'s standing rule).

A saved root **without** a `Transform` takes the placement itself, with its rotation as given (not normalized). The
copy may also be linked under a live entity of the destination, which the editor's drop does; the root keeps its
place among that entity's children, at the end.

### 17.5 Addressing

A script names a file by its `res://` path. The read goes through the VM's virtual file system, so the editor's
play session and 5.1.1's pak swap the backend under the same path. The path is normalized first, so two spellings
of one file are one entry. The read is capped at the VM's heap limit, checked from the file's size before a byte
is read and again after, and a prefab is **parsed once per World binding** and kept until the binding ends: an edit
to the file reaches the next binding, and a failed read is not kept, so a file made good is read again. A build
without the reflect tools has no component serializers; it refuses a path-taking `spawn` after checking its
arguments.

A prefab's references are a scene's: asset references are GUID strings (a `MeshRenderer`'s `mesh` and `material`
in the example below), resolved by the same resolver a scene uses. A prefab carries no path to another asset.

### 17.6 Non-goals

No per-instance override, no nested prefab and no variant: an instance is a flat copy (17.4), and a prefab inside a
prefab is two files and two spawns. There is no binary form until cooked scenes exist (section 18): a prefab ships
in the pak as the text it is, and the cooker's scene work is its trigger.

### 17.7 Worked example

A crate with a lid, saved from the editor with the crate as the one selected root (canonical form, key order of
section 2.4; the crate's stored position is zero, the lid's offset is local to the crate, and the mesh and material
are GUIDs):

```json
{
  "version": 1,
  "entities": [
    {
      "id": 1,
      "name": "Crate",
      "components": {
        "engine::Transform": {
          "position": {
            "x": 0,
            "y": 0,
            "z": 0
          },
          "rotation": {
            "x": 0,
            "y": 0,
            "z": 0,
            "w": 1
          },
          "scale": {
            "x": 1,
            "y": 1,
            "z": 1
          }
        }
      }
    },
    {
      "id": 2,
      "name": "Lid",
      "parent": 1,
      "components": {
        "engine::Transform": {
          "position": {
            "x": 0,
            "y": 0.5,
            "z": 0
          },
          "rotation": {
            "x": 0,
            "y": 0,
            "z": 0,
            "w": 1
          },
          "scale": {
            "x": 1,
            "y": 1,
            "z": 1
          }
        },
        "engine::MeshRenderer": {
          "primitive": 2,
          "color": {
            "x": 0.5,
            "y": 0.5,
            "z": 0.55
          },
          "mesh": "00000000000000000000000000000000",
          "meshIndex": 0,
          "material": "00000000000000000000000000000000"
        }
      }
    }
  ]
}
```

Entity 1 has no `parent`, so it is the file's one root; entity 2 names it. Spawned at position `(4, 0, 2)` with a
quarter turn about Y and unit scale, the copy of entity 1 sits at `(4, 0, 2)` turned a quarter turn, and its lid
sits half a unit above it, turned with it. Adding a second root with no `parent` would make the file a scene and
no longer a prefab.

## 18. Reserved for future formats

- **Cooked / `.pak` binary formats** — Phase 3+, owned by the cooker; own version field, docs/04:51
  applies unchanged. Section appends here. Still unowned: the `.pak` container itself and cooked
  scenes. The cooked **mesh** container is section 9, the cooked **texture** container is section 10,
  the cooked **skeleton** container is section 12, the cooked **animation** container is section 13,
  the cooked **audio** container is section 14 and the cooked **script** container is section 16.
- **Cooked / binary materials** — the pak-rev cooker work, together with cooked scenes. Until then
  every consumer, editor and runtime alike, reads `.aeromat` through `engine/reflect`'s parser, and a
  binary material would be a second reader with no second producer. Task 3.4.1 recorded the decision;
  the trigger is the `.pak` container itself.
- **Cooked animation clips (`.aeroanim`)** — **section 13** since task 3.5.2, referencing section
  12's skeletons by `sourceNodeLocalId` and carrying its own version field.
- **Cooked audio clips (`.aerowave`)** — **section 14** since task 3.7.1, the tree's fourth
  first-party binary format, carrying its own version field. It is the only one of the four whose
  bulk region has an external byte anchor (14.10).
