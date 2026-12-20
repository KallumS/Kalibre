# Instant Virtual Instrument, built into Kalibre

`Source/` is copied unchanged from KallumS/Instant-Virtual-Instrument at
5c26793 (its main branch). Since JUCE went (0199 layer 7, piece 9) it isn't
built: Kalibre plays its own copy, written again from this one
(`Source/Engine/Ivi`, decision 0067 and 0199 layer 4), and the tests hold it
to this one's answers (`Tests/App/References/ivi/`). Fix it there, copy it
here again (`tools/update_engines.py`), and carry the change into Kalibre's.
