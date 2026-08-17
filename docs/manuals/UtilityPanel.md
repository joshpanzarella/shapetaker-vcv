# Utility Panel: Operating Manual

*A blank panel that knows when the gap is the wrong size.*

## Description

Utility Panel fills the unused space between modules without requiring a drawer full of fixed-width blanks. It can be resized from 2 HP to 64 HP in single-HP steps, keeps the Shapetaker leather grain at a consistent scale, and saves its width with the patch.

## Initial Operation

1. Add Utility Panel to the rack. A new instance enters at 2 HP.
2. During its first few display frames it looks for the nearest modules on the same row and, when it finds a bounded gap, expands to fill it.
3. Drag either edge to resize it manually.
4. Double-click the panel, or choose **Fit to surrounding gap** from the context menu, whenever the neighboring modules change.

## Architecture

### Edge Handles

A narrow strip along each edge is the resize handle. Drag the right edge to move the right boundary while the left stays put; drag the left edge to move the left boundary while the right stays put. Width is rounded to the nearest whole HP and clamped between 2 HP and 64 HP.

Rack still owns collision checking. If a requested width or position would overlap another module or fall somewhere Rack cannot accept, the panel returns to its previous size and position.

### Fit to Surrounding Gap

Auto-fit finds the nearest module ending to the left of the panel's center and the nearest module beginning to its right. It moves the panel to the left boundary and fills the measured space, rounded to whole HP and capped at 64 HP.

At the left edge of the rack, x = 0 can serve as the left boundary. The right side must be bounded by a module; an open-ended row does not imply a useful width, so auto-fit leaves the panel unchanged.

### Aesthetic Design

The leather background is tiled at a fixed density instead of stretched as the width changes. The upper and lower screws remain centered on the current panel width.

## Calibration and Advanced Settings

The context menu contains:

- **Fit to surrounding gap:** Runs the same measurement used when a new Utility Panel is placed.

## Operating Considerations

- **Fresh placement versus patch recall:** A new panel begins at 2 HP and attempts to auto-fit. A panel loaded from a saved patch restores its saved width and does not auto-fit over the recalled layout.
- **Row tolerance:** Neighboring modules must be on the same rack row. Modules displaced substantially above or below the panel are ignored.
- **Width limits:** Gaps narrower than 2 HP or wider than 64 HP are clamped to the supported range, subject to Rack accepting the result.
- **Double-click target:** Double-clicking either resize edge or the panel body runs auto-fit.
