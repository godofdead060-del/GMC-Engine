# Project Horizon — World Design Document

## Creative direction

Project Horizon is an original coastal-region open-world action-adventure. Its identity is built around a dense modern city, working harbour, old neighbourhoods, inland communities and a rugged natural perimeter. The setting, cast, businesses, missions, vehicles and soundtrack will be original.

## Region layout

The first production map is divided into streaming cells. The following is a logical region plan, not a final square-kilometre commitment.

### 1. Meridian City
- Financial skyline, mixed-use towers, civic plaza and apartment districts.
- Multi-lane boulevards, elevated roads, underpasses and pedestrian streets.
- Shops and public buildings introduced as modular interiors.
- Dense pedestrian/traffic simulation in selected high-priority districts.

### 2. Old Quay
- Working harbour, fish market, repair yards, ferry terminal and warehouses.
- Narrow streets and layered building interiors.
- Strong ambient audio identity: gulls, engines, vendors and dock machinery.

### 3. Sunline Coast
- Public beaches, promenade, hotels, marinas and small islands.
- Water-focused activities and selective planar reflections.
- Weather-driven waves, wet sand and shoreline foam.

### 4. Greenbelt
- Villages, farms, reservoirs, forest roads and utility infrastructure.
- Lower-density traffic and longer NPC travel routes.
- Terrain and vegetation LOD are central performance requirements.

### 5. Highland Reserve
- Steep roads, wooded slopes, viewpoints, lakes and trails.
- Fog and weather visibility changes.
- Streaming boundaries must avoid visible pop-in along winding roads.

### 6. Industrial Reach
- Freight yards, factories, logistics depots, airport service roads and rail interchange.
- Vehicle-heavy simulation zones with distance-based AI budgets.

## First playable district: Old Quay / Meridian waterfront

The prototype currently contains a greybox district with:
- A central boulevard and cross street.
- Building masses and placeholder windows.
- Street-tree blockout geometry.
- A harbour terminal mass.
- A waterfront destination marker.
- One player controller and one arcade test vehicle.

The greybox is for validating scale, camera, movement and the core play loop. It is not final art or a representation of the full map.

## World simulation rules

- The world is split into cells with explicit load/unload ownership.
- Critical gameplay state is saved independently of transient visual state.
- NPC schedules use local simulation time and distance-based update rates.
- Traffic and crowd simulation are budgeted by relevance and visibility.
- Weather is deterministic from a saved world seed and time state.
- Interior spaces load as adjacent streaming cells or authored sub-scenes.
- Mission-critical characters and objects cannot be unloaded while referenced by active mission state.

## Story and mission direction

The narrative is intentionally not locked until the core setting and gameplay prototype are validated. The story will use original protagonists and a conflict rooted in the region's civic, commercial and environmental pressures. Main missions, side stories and player choices will share a mission-state framework rather than separate one-off scripts.

## Accessibility and platform parity

- Keyboard/mouse and controller are first-class PC input modes.
- Android receives touch movement, camera and interaction controls.
- Critical gameplay interactions must not depend on a high-end graphics effect.
- Subtitles, adjustable camera sensitivity, remappable controls and scalable UI are required.
