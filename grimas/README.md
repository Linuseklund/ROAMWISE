# Grimas

A grey 3D face in the browser that you pull into expressions with the mouse or your fingers, record, and save as video or motion data. Made for motion references.

Open `index.html` through any web server (`npx serve grimas`). There is no build step.

## Using it

- **Pull** a brow, eyelid, cheek, nose, lip, mouth corner, the chin or an eye. Drag beside the face to turn the head, hold Shift to tilt it. Scroll or pinch to zoom; double-click beside the face to reset the view.
- **Record** waits until you touch the face, then records until Stop (60 seconds at most).
- **Add layer** plays the take and replaces only the parts you move, like automation in a music program. Do the brows in one pass, the mouth in the next, the head last.
- **When I let go** decides whether a part stays where you put it or springs back.
- **Save** renders an MP4 frame by frame from the trimmed take (24, 25, 30 or 60 frames per second), a PNG, a CSV with the same columns as ARKit data from Live Link Face, or a take file that can be opened again.

Keys: Space play, R record, L layer, B blink, M both sides, 0 to 9 expressions, arrows turn the head, Ctrl/Cmd+Z undo.

## Files

| File | What it does |
| --- | --- |
| `face.js` | Loads the model, mixes the 53 expressions, bends the neck, finds what the pointer hits |
| `pull.js` | Turns a drag on a spot into expression values |
| `take.js` | Takes, recording and layers |
| `look.js` | Clay material, light, painted brows, camera |
| `save.js` | MP4, PNG, CSV and take files |
| `app.js` | The page itself |
| `face.json` | The model, packed by `tools/build_face.py` |

## Credits

The face is [ICT-FaceKit](https://github.com/USC-ICT/ICT-FaceKit) by the USC Institute for Creative Technologies, MIT licence (`LICENSE-ICT-FaceKit.txt`). [three.js](https://threejs.org) and [mp4-muxer](https://github.com/Vanilagy/mp4-muxer), both MIT, are in `vendor/`.
