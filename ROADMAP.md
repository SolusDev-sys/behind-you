# Roadmap

Tick an objective when it is done and verified. The order and scope of the open milestones can
change.

## Done

- [x] 1: Live webcam preview
- [x] 2: Person detection and the alert decision
- [x] 3: Desktop-corner notifications
- [x] 4: Main window layout

## 5: Measure and meet the performance targets

Known so far, on the target laptop: 116.8-118.0% of one core with the window visible, and about
25 ms from an alert to its popup. The 150-215 ms from a person appearing to the alert is
calculated, not measured (`src/presence_tracker.hpp`).

- [ ] Measure CPU with the window visible and minimized, only the user in view (3 runs each)
- [ ] Replace "low CPU use while idle" in `CLAUDE.md` with a number, based on that measurement
- [ ] Measure appearance to popup over at least 20 real walk-ins; report the median and the worst
- [ ] Reduce idle CPU, one measured change at a time. First candidate: skip inference while the
      picture is unchanged. A lower fixed rate would use up the little room left in the 250 ms

## 6: Detection accuracy

Nothing measures missed or false alerts today, and the default model is the weakest on distant
people (`models/README.md`).

- [ ] Evaluation tool that runs local clips and counts missed and false alerts. The clips have to
      be recorded first, with the consent of the people in them, and stay in the git-ignored
      `tests/data/clips/`
- [ ] Compare the 256x416 and 384x640 models on those clips
- [ ] Choose the default model, score threshold and confirmation count from the results

## 7: Run in the background

- [ ] Tray icon with Open, Pause/Resume and Exit; closing the window keeps the app in the tray
- [ ] Pause releases the camera, so its light goes off
- [ ] No console window; diagnostics go to a log file
- [ ] Optional start with Windows, off by default
- [ ] Only one running copy

## 8: Settings

The camera index, cooldown and thresholds are constants in the code today.

- [ ] Settings window, saved per user and restored at start
- [ ] Camera choice
- [ ] Alert sensitivity and cooldown
- [ ] Notification corner and monitor (today: bottom right of the primary screen)

## 9: First release

- [ ] CI that builds and runs the tests that need no camera or model
- [ ] Package that runs on a PC without the build tools, with the model and license texts included
- [ ] README section for users: install, first run, privacy (what is processed and stored)
