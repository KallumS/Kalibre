# 0149. Drawing a wavetable with the mouse

## Context

30 November: the musician asked for a modulator whose curve is drawn with
the mouse. The Wavetable modulator (0012) was meant to be one: the guide
said "draw it, or load a sample as the shape". But nothing let the mouse
draw on it; its shape could only come from a sample.

## Decision

- The **Wavetable** is the drawn one, named **Drawn Wavetable** in Add >
  Kalibre > Modulators and its kind menu (its panel still says Wavetable).
- Its shape in the panel is drawn on: **drag across it** and each point
  under the pointer takes the height it's at (`modulation::drawLine`
  between each two places the mouse reached, so a fast drag leaves no
  gaps). **Shift-drag** draws a straight line from where the drag began.
  The pointer is a crosshair over it; the tooltip says how.
- A drag is **one undo step** ("Draw the Shape"), as the knobs are: the
  shape changes as the mouse moves and the engine plays it at once.
- A table coarser than 256 points (the first sine has 64) is made finer
  before it's drawn on (`modulation::drawable`), the same shape. A sample's
  shape drawn on is no longer the sample's (`tableFile` cleared).
- Where the picture starts in the cycle is its Phase: drawing and showing
  both read from it, so what's drawn is where it's seen.
- The shape is shown bigger: the knobs, two by two (0148), take what they
  need at the bottom and the shape the rest (30 to 140 points high).
- The Shape button's menu adds **Smooth the Shape**, **Start Again from a
  Sine** and **Flat Line**, each one undo step.
- Print (0148) prints a drawn shape like any other.

## Consequences

Tested first: a line sets every point it spans, backwards the same,
wrapping past the end, held to -1..1; smoothing rounds a step; a coarse
table made finer is the same shape. In the app: a drag along the top from
a quarter to three quarters of the way across sets that stretch to the top
and leaves the rest; Shift draws a straight line whatever the drag did on
the way; each drag is one undo step; an LFO's shape isn't drawn on.
Not yet tried with a trackpad on the Mac.
