# Phase F gate artifact — the workflow project

**Gate (docs/tasks/phase-F.md):** *Open the editor and it fills the screen; drag a model in from the file manager and
it imports; click the object under the cursor, even one standing behind another object's bounding box, and delete it
with the Delete key; select a camera and see what it sees; create a script and a second scene from the browser and
switch scenes from the breadcrumb; save a script while the game plays and see the change at once.*

**Artifact:** an Aero project committed in this folder — two scenes, an imported model with a cube standing behind
its bounding box, a camera, and a script. It is data, not a build target: nothing here is `add_subdirectory`'d.

F.1.1 commits the project — a TypeScript project, with a model file kept outside it to drag in — and every story's demo
starts from it; this page states what it has to show, and the sections below say what is in it.

## The gate as a scenario

- Given the editor was last closed full screen, or has not run before, when I start it, then its window fills the
  screen.
- Given this project is open, when I drag a model file from the file manager onto the Assets panel, then it is copied
  into the folder shown and imports.
- Given the cube standing behind the model, when I click a pixel of the cube, then the cube is selected and not the
  model whose bounding box covers it, and when I press Delete, then the cube is removed and one Undo brings it back.
- Given the camera, when I select it, then the viewport shows its frustum and what it sees.
- Given the Assets panel, when I create a script and a second scene from it, then both exist, and when I click the
  scene's name in the breadcrumb, then I can switch between the two scenes.
- Given the game is playing, when I save a change to the script, then the running game follows it at once.

## How the demo is built up

Phase F is cut into four stories, in the `## Stories` section of `docs/tasks/phase-F.md`. Each story makes more of
the scenario run, and each one's demo starts from this folder and takes about two minutes:

1. **Open, drop, click, delete.** The editor opens full screen, a model dragged in from the file manager imports, a
   click selects exactly the object under the cursor, and Delete removes it.
2. **A viewport that reads.** One click selects a whole model and a second its part, the view-axis widget draws its
   axes, a selected camera shows its frustum and its view, and the view options live in the View menu.
3. **Scripts and scenes in the browser.** New Script and New Scene are created where the assets are, a scene opens on
   a double-click and from the breadcrumb's list, each scene shows a picture, and the panel that edits the selection
   comes forward by itself.
4. **Save and see.** A saved script, material or model reaches the running game within the recorded budget.

## What is in this folder

```
phase-F-workflow/
├── README.md
├── project/                          the Aero project (language "ts"); open this folder
│   ├── .gitignore                    "/Library/": the editor writes Library/ on first open and git leaves it out
│   ├── project.json
│   ├── tsconfig.json                 what the editor writes for a TypeScript project; kept so the bytes stay put
│   ├── assets/models/boat-row-large.glb (+ .meta)           the Kenney rowboat, two meshes: hull and oars
│   ├── assets/models/Textures/colormap.png (+ .meta)        its colour map
│   ├── assets/scripts/bobber.ts (+ .meta)                   bobs its entity; SPEED is a module-level constant
│   ├── assets/materials/cube.aeromat (+ .meta)              the scripted cube's blue material
│   ├── scenes/main.scene.json        the opening scene: camera, sun, sky, the rowboat and a red cube behind its oars
│   └── scenes/scripted.scene.json    the default scene with its cube scripted and painted
└── drag-in/                          kept OUTSIDE the project, for the drag-in demo
    ├── boat-sail-a.glb               a second Kenney model
    ├── Textures/colormap.png         the colour map it names
    └── License.txt                   the Kenney licence, verbatim (CRLF line endings)
```

The two scenes were written by the editor's own code (the default scene, a typed write for the camera, the sun's
position and the cube, and a drop of the model at the origin) and `tests/editor/workflow_sample_test.cpp` (FW1-FW6)
rebuilds them the same way and compares, so neither file can drift from what the editor writes.

## Open it

Run `aero_editor`, choose File > Open Project and pick `project/`, or copy that folder first. The editor creates
`Library/` there (the asset cache, the editor state, the script declarations); `project/.gitignore` keeps it out of
git. The editor opens `main.scene.json`. Its camera stands at the editor's default view, so the scene camera and a
fresh editor show the same picture; the sun is moved off the boat so its icon never covers a click on the hull.

## Where the models come from

Watercraft Kit 2.1 by Kenney, https://kenney.nl/assets/watercraft-kit, released under Creative Commons Zero (CC0);
credit is optional and the licence text is `drag-in/License.txt`. Five vendored files, each checked against the SHA-256
below:

| File | SHA-256 |
|---|---|
| `project/assets/models/boat-row-large.glb` | `25eed6585c7398654522d338ec575509615443887362ca8e598559b4eca142a3` |
| `project/assets/models/Textures/colormap.png` | `311138350e74e35c5497a1bd8076a01740b7c302bed11027639fa553459a68de` |
| `drag-in/boat-sail-a.glb` | `35c8e2adae1d3f0fe9d0e37c65422f1c6c6f1f10d818f9bde273a9da264eef4c` |
| `drag-in/Textures/colormap.png` | `311138350e74e35c5497a1bd8076a01740b7c302bed11027639fa553459a68de` |
| `drag-in/License.txt` | `f5f520f81277128fb422aebe334d2f08e6d8e5f7face6008885d8ff920253724` |

`.gitattributes` stores `License.txt` byte for byte (`-text`), so a Windows checkout keeps its CRLF.

## Story 1, click the object under the cursor (F.1.1's part)

With `main.scene.json` open at the default view:

1. The scene shows the rowboat with a red cube behind its stern, seen past the right oar. Click a pixel of the cube's
   right-facing side between the oar's blade and the hull's stern: the Hierarchy selects "Cube", and the outline is
   drawn around the cube alone. The oar's bounding box covers that pixel, and it does not win.
2. Click the hull's right side: the child "boat-row-large" is selected, not the root of the same name. Click the right
   oar's blade: "paddles" is selected.
3. Click the air between the right oar's shaft and the hull's rim, where nothing is drawn and the cube is not behind:
   the selection clears.

Deleting the cube with the Delete key is F.1.3's part of the story, and selecting the whole boat with one click is
F.1.2's.
