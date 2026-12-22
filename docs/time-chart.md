# Time charts

A `TimeChart` plots a value that changes while it is watched, such as a
download's speed or a sensor's reading: a filled line with the newest point at
the right. `examples/chart` shows two of them.

![Two charts sharing a time axis and a mark](images/time-chart.png)

```xml
<Grid rows="*,*" padding="20">
    <TimeChart id="temperature" row="0" axiswidth="44" timeaxis="false" color="#C42B1C" darkcolor="#FF7882" />
    <TimeChart id="fan" row="1" axiswidth="44" />
</Grid>
```

```cpp
auto* temperature = window.getById<velo::TimeChart>("temperature");
temperature->addPoint(seconds, degrees);  // Each time there is a reading
```

Times are in seconds, on any clock that doesn't go back. The app decides how
often to add points: four a second make a smooth line without much repainting.

## The time axis

- `setTimeSpan()` (`timespan`) is how much time the chart shows: 60 seconds by
  default, or 0 for everything since the first point.
- The right edge is the time of the last point. `setNow()` moves it further, so
  the line keeps moving while no points come.
- `timeaxis="false"` leaves out the ages under the chart, for charts stacked
  over one that has them.
- Points closer together than 2 px are averaged over equal steps of time. The
  steps don't move with the line, so its shape stays the same as it scrolls. A
  short peak looks lower over a long time span.
- A chart keeps 40,000 points. When it is full, it averages pairs in the older
  half.
- A NaN value leaves a gap in the line. Use it while there is nothing to measure.

## The value axis

The axis starts at zero, and its top is a round number above the highest value
in view. Negative values are drawn at zero. `setMinAxisMaximum()`
(`minaxismax`) keeps the top from going below a value, so that small noise
doesn't look large.

The labels are plain numbers. Put the unit in a label above the chart, or set
`formatAxis`. `formatValue` gives the text for a marked value, and `formatAge`
the one for how long ago it was (`12 s ago`, `5 min ago` and `Now` by default).

Give charts under each other the same `axiswidth`, so their time axes line up
however long their numbers are.

## The mark

Over the chart, the pointer marks the nearest point and shows its value and
age. The mark stays under the pointer while the line moves. A chart takes the
focus too: Left and Right move the mark, Home and End take it to the ends and
Esc removes it. There is nothing to mark before the first point or in a gap.

`onHoverChanged` runs when the user moves the mark. To mark the same moment in
two charts with the same time span:

```cpp
a->onHoverChanged = [=] { b->setHoverPosition(a->hoverPosition()); };
b->onHoverChanged = [=] { a->setHoverPosition(b->hoverPosition()); };
```

## Limitations

- One line per chart, and no negative values, other axis scales or zooming.
- Charts have no text alternative for screen readers, as VeloUI has no support
  for them yet. Show the current value in a label too.
