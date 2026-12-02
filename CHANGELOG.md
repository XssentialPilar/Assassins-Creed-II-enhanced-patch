# Changelog

## v1.3.0

### Gameplay and physics

- Use a high-resolution Direct3D presentation pacer for the default 60 FPS compatibility mode when using a high-refresh display. Resume pacing from a fresh interval after a stall.
- Add an opt-in unlocked mode for display modes above 60 Hz. Pass the measured frame step to Havok with a 50 ms cap, and adapt cloth velocities, deformable-body timing, and joint damping to the simulation step.
- Reduce the combat regroup timer from 2 to 1.5 seconds for applicable larger encounters. Mission-specific delays still apply. Set `FasterRegroup=0` to retain the original timer.
- Add optional NPC reaction cooldown and avoidance padding controls. The default settings preserve the stock reaction interval and avoidance radius. [Gameplay settings and campaign measurements](docs/gameplay.md)

### Input and prompts

- Switch the active profile and button prompts when the player uses a controller, keyboard, or mouse. Remember the last keyboard profile and restore it after controller disconnect.
- Detect controllers connected after launch. Keep the keyboard profile active at startup when no physical controller is present.
- Keep overlay shortcuts from triggering input-profile changes, preserve real-time keyboard bindings and pressed states, and fix a missing left-shoulder prompt tile.

### Co-op preview

- Offer a separate manual build with two lobby seats, independent character and ready states, and private-network exchange of the active player's position.
- Each peer retains its own campaign and simulation. A second controllable actor, a shared world, and split-screen remain future work. [Co-op guide](docs/coop.md)

### Verification and downloads

- Release assets include Windows setup, the standard manual ZIP, the Co-op Preview ZIP, and companion SHA-256 files.
- The supported target remains Steam app 33230, Windows build 1843459. High-refresh testing in campaign preceded this release. Physical controller combinations, two-PC co-op, swinging platforms, and the glider mission still need targeted verification.

[Previous releases](https://github.com/XssentialPilar/Assassins-Creed-II-enhanced-patch/releases)
