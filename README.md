# MusicBrew

GarageBand-style DAW for Pop!_OS, with an intuitive Drummer and an analog-style sound engine. See [docs/DESIGN.md](docs/DESIGN.md).

## Status

Milestone M0 (app skeleton) is in: a Qt 6 window in both themes, a transport and metronome running through PipeWire. See [docs/BUILDING.md](docs/BUILDING.md) to build and run it.

**Updating an existing copy** (the middle command fetches SpaceBrew and VoxBrew, which are linked repositories):

```bash
git pull
git submodule update --init --recursive
cmake --build build
```
