# AceReflect and the property archive

[Build](AceBuild.md) · [Workshop](Projects.md) · [Door declarations](../../Games/Workshop/Plugins/Mechanisms/Source/Mechanisms/Public/Mechanisms/Door.h) · [Runtime API](../Source/Runtime/Reflection/Public/Reflection/Registry.h)

## Try a reflected component

From the checkout, build Workshop with [AceBuild](AceBuild.md) or the `workshop-debug` preset. Use one matching launcher throughout. The following commands inspect types, open a door at a chosen angle, save it and render the result. Choose a new filename each time.

```powershell
$room = '.\Engine\Binaries\Windows\workshop-debug\AceLauncher.exe'
& $room --inspect
& $room --inspect 4101
$save = "Games/Workshop/Saved/Door-$([guid]::NewGuid()).aceprops"
New-Item -ItemType Directory -Force Games/Workshop/Saved | Out-Null
& $room --inspect 4101 --edit 11 64 --call 21 --save $save
& $room --door $save
```

![Workshop showing the 64 degree opening saved by the inspector](Images/WorkshopDoor.png)

`--inspect` enumerates a registry supplied by the game. With a type ID, the [inspector](../Source/Runtime/Reflection/Private/Inspector.cpp) uses the property bindings for reads, edits and calls. It contains no reference to a door. Place `--load FILE` before the edits, repeat `--edit MEMBER VALUE` and `--call FUNCTION [ARGUMENT]` as needed, and put `--save NEW_FILE` last. Use `--door FILE --capture NEW.bmp` for an offscreen render. Without an archive the scene uses its project defaults.

| ID in type 4101 | Exposed behavior |
|---|---|
| 11 | Opening angle, 0 to 105 degrees. The default is 80. |
| 12 | Lock state. Editable and saved. Scripts cannot change this field. |
| 13 | Open state. The room starts in this position when it loads the archive. |
| 21, 22 | Open or close. The open operation observes the lock. |
| 23 | A switch event taking a Boolean. Try `--call 23 true`. |
| 24 | An internal service operation. The inspector rejects this call. The private latch operation has no binding at all. |

## Opt in

Add `Reflection` as a public module dependency. List each annotated public header under both `sources` and `reflect` in the [module rules](../../Games/Workshop/Plugins/Mechanisms/Source/Mechanisms/Mechanisms.acemodule). Include `Reflection/Annotations.h` and declare `void Register<Name>(Registry&)` in `Ace::Reflect`. The declaration for Mechanisms is an example. Call the generated registration function once per registry. Each object owns its state and shares immutable type information, so it remains valid after its registry is destroyed. Registering a module stages a copy before publishing all its types.

```cpp
namespace Ace::Example
{
    ACE_RECORD(Component, 5001, 2, "Dial")
    struct Dial
    {
        ACE_FIELD(11, "Amount", "Motion", "deg", Edit | Save | Script, 0, 90, 1)
        float amount = 45.f;

        ACE_CALL(21, "Reset", Script)
        void Reset();

        ACE_EVENT(22, "Enabled", Script)
        void Enable(bool value);
    };
}
```

- `ACE_RECORD(kind, typeID, version, "display")` precedes a `struct` or `class`. Kinds are `Struct`, `Class` and `Component`. Type IDs are positive 32-bit integers unique within a registry. Versions start at one.
- `ACE_ENUM(typeID, version, "display")` precedes a single line such as `enum class State { Off = 0, On = 1 };`. Names and explicit integer values must be unique. This first version supports enumeration of enum metadata.
- `ACE_FIELD(id, "display", "category", "units", permissions[, min, max[, oldID]])` precedes a public field with a C++ initializer. The generated accessor reads the default from a default-constructed object. `None, None` omits the range when specifying a legacy ID. Numeric limits are inclusive. Stable IDs are local to the type and shared across properties, aliases, calls and events.
- `Edit` allows inspection and editing, `Save` includes the value in an archive and `Script` permits script reads and writes. Combine with `|`. No permission is inferred from C++ visibility. Expose read-only gameplay state through a checked operation when a direct write would violate a game rule.
- `ACE_CALL(id, "display", Script)` and `ACE_EVENT(id, "display", Script)` bind public methods. Use `Internal` to prevent invocation through the script or console boundary. Events carry a distinct flag for a future graph palette. The current runtime invokes them synchronously. A call validates its argument count and types and checks the resulting field ranges on a copy. External side effects are the method's responsibility.

### Supported C++20 subset

Use one `namespace Ace::Name` line followed by its brace. Put each annotation on its own line directly above the declaration. Put record braces and access specifiers on separate lines. Each annotated declaration fits on one line. Empty lines and whole-line `//` comments are allowed. Use plain quoted metadata without escape sequences. Place method definitions in a `.cpp` file. Use value types that can be copied and default constructed, without bases, nested types, templates or conditional declarations in the annotated record.

Supported fields and single value parameters are `bool`, `int`, `float`, `std::string`, `Ace::Reflect::ObjectRef` and `Ace::Reflect::AssetRef`. Methods return `void` and accept zero or one parameter by value. References, pointers, overloads, qualifiers and default arguments are outside this subset. The tool reads the annotated declarations directly. The C++ compiler then checks the generated member pointers. A declaration using other C++ syntax can remain an ordinary, unannotated implementation detail outside these records.

## Generation and validation

The CMake bootstrap builds `AceReflect` on the host. Both build paths run it before compiling `Generated/<Module>.reflect.cpp`. The generator writes only changed output and checks the whole module before writing. It reports source locations for duplicate IDs, unsupported signatures and private annotations. Cross-module collisions are checked at registration. Release passes `--strip-editor` to omit display names and categories while retaining stable IDs, ranges, units and callable names. Shipping uses the same stripped metadata. A generated `Ace::Reflect::RegisterLinkedTypes` function registers the reflected dependencies of a launcher or editor. Call it once for a fresh registry, or use explicit module registrations for a subset. See the [plugin API](PluginAPI.md).

```powershell
& .\Engine\Binaries\Windows\workshop-debug\AceReflect.exe --module Mechanisms --check --output Engine/Intermediate/Build/workshop-debug/Generated/Mechanisms.reflect.cpp Games/Workshop/Plugins/Mechanisms/Source/Mechanisms/Public/Mechanisms/Door.h
```

`--check` reports stale output without writing. `AceReflect.Fresh.Mechanisms` runs that check against the active configuration. `AceReflect.Diagnostics` verifies generated classes and structs, malformed input, preserved output and stripped labels.

## AceProperties 1

Each file contains one object. The first line holds the magic, archive version, type ID and type schema version. Each following line contains a field ID, value tag and value. The final line is `end`. Supported tags are `bool`, `int`, `float`, `text`, `object` and `asset`. Text uses a quoted single-line value. Floating-point text round-trips independently of the current locale.

```text
AceProperties 1 4101 2
11 float 64
12 bool false
13 bool true
end
```

Keep IDs stable through source renames. If a previously saved field also changes ID, increase the type version and declare its old ID. The [v1 fixture](../../Games/Workshop/Content/Fixtures/Door-v1.aceprops) stores the previous swing field as 1. Version 2 loads it into `angle` at ID 11. New fields start with their current defaults. The old ID is valid only for older schemas. A duplicate assignment, unknown field, future version, incompatible tag, unresolved reference or invalid value rejects the entire load. The inspector requires a fresh output path and writes only after the requested operations succeed.

Object and asset references use separate tables of 64-bit stable IDs. Zero is null. Bind each referenced ID to its current nonzero session handle before loading. Handles never enter the archive. This is a binding interface for future world and asset services. RTS command logs, checkpoints and simulation storage remain independent.

`Reflection.Registry`, `Mechanisms.Door` and `Workshop.Properties` verify these behaviors, including reopening changed angles in separate launcher processes and comparing the actual rendered images.
