# The audio UAT, its 22 fixes and three new things (23 December 2026)

On from 2026-12-23-uat-colours-maps-chat-history.md: the review's fixes, Builds 950 and 951, the UAT of the audio and every export (docs/uat/2026-12-23-audio).
Kept so the reasons and the route aren't lost when the session's context is
compacted. Your messages and Claude's replies are in full; each tool call (a
command, a file written, a search) is listed in one line by what it did,
without its output. Private details (an email address) and the harness's
internal reminders are removed, as are the automatic "background task
finished" notices. Messages you sent while Claude was working are marked so.

4 messages from you, 47 replies, 225 tool calls.

## You (2026-12-23 20:51)

The Mac app failed

## Claude (2026-12-23 20:51)

- *mcp__ccd_turn__update_plan*: I'll find out why the Mac app part of Build 951 failed.
- *Bash*: Read Build 951's parts and results once
- *Bash*: Read GitHub's note on the Mac part
- *Bash*: Check GitHub's public status page

## Claude (2026-12-23 20:52)

GitHub never gave the Mac part a machine, so nothing was built or tested. I'm restarting that part alone.

- *Bash*: Restart only the Mac part of Build 951

## Claude (2026-12-23 20:52)

The Mac part is back in the queue. While it waits, I'll write the script that measures the exported files, so the UAT can start as soon as the app exists.

- *mcp__ccd_turn__update_plan*: The Mac part is queued again, so I'll get the measuring ready meanwhile.
- *Bash*: Read the audio UAT plan, its sounds and the notes on Build 951
- *Bash*: Write the measuring script and try it on sounds whose answers are known
- *Bash*: See where the session notes mention this build
- *mcp__ccd_turn__update_plan*: True
- *Bash*: Make the tones steady and check the dither reading against known dither

## Claude (2026-12-23 20:53)

The dither reading is right: it tells one dose from two, none at all, and the same noise on both sides. The sounds just need making again, since that step tripped on how I ran it.

- *Bash*: Make the test sounds again and measure ffmpeg's and the Mac's own converters
- *Bash*: Note the restart in the session record
- *Bash*: Commit and push the note without starting a build
- *mcp__ccd_turn__wrap_up*: Build 951's Mac app never got a machine from GitHub, so nothing of it was built or tested. I've restarted that part alone; it was queued ...

## Claude (2026-12-23 20:53)

**The failure wasn't Kalibre.** GitHub never found a Mac to run that part on. It gave up after 15 minutes without building or testing anything, and its own note mentions a shortage of Macs. The Windows app, the Linux app and the Linux tests all passed.

**I've restarted the Mac part alone.** It was back in the queue when I last looked, a little before 9 pm. The build will still have a red mark overall, because the two new memory checks failed in it. They're fixed for the next build, but that fix hasn't been tried yet.

**The audio UAT hasn't started, because there's still no Mac app to test.** While it's queued, I got the measuring ready:
- **Measuring script:** it covers nulls, volume, pitch, loudness, timing and dither, and doesn't use Kalibre to read the files. I tried it on sounds where I already knew the answer, and it got them right.
- **Test sounds:** one set had a fault of my own making that would have hidden small conversion errors. I've made that set again.
- **Something to compare with:** I measured two other sample rate converters going from 44.1 to 48 kHz, on tones up to 18 kHz. The Mac's own keeps unwanted sound at least 137 dB below the tone, and ffmpeg's at least 95 dB. Kalibre will be measured the same way.

When **macOS app** has its green tick, tell me and I'll download it and start the 41 checks. If it fails again within about 15 minutes, it's most likely the same shortage. Tell me then too, and I'll check and restart it.

## You (2026-12-23 21:21)

Mac stopped again

## Claude (2026-12-23 21:21)

- *mcp__ccd_turn__update_plan*: I'll see why the Mac part stopped this time.
- *Bash*: Read the Mac part's result, GitHub's note and its status page
- *Bash*: See how the Mac app is made on GitHub and what's built here

## Claude (2026-12-23 21:21)

Same cause as before: no Mac was free. I'll restart it as I said I would, and check whether this Mac could make the same app if GitHub keeps failing.

- *Bash*: Restart only the Mac part of Build 951
- *Bash*: See GitHub's recipe for the Mac app and the builds already here

## Claude (2026-12-23 21:21)

There's room to build the same release app here: it takes far less disk than the test builds. I'll make one in my temporary folder with GitHub's own recipe, so it's ready if you'd like to use it.

- *mcp__ccd_turn__update_plan*: The Mac part is queued again; I'm building a spare app here meanwhile.
- *Bash*: Build the release app in the temporary folder with GitHub's settings
- *Bash*: Run the core tests on the release build and package the app as GitHub does
- *mcp__ccd_turn__wrap_up*: Which app should the audio UAT use?

## Claude (2026-12-23 21:25)

**It stopped for the same reason as before:** GitHub had no Mac free and gave up after 15 minutes. Nothing was built, so this still tells us nothing about Kalibre. I've restarted that part again, but it could happen a third time because the shortage is on GitHub's side.

**So you're not stuck waiting, I built the same app on this Mac.** It has the same code as Build 951, uses GitHub's own recipe, and calls itself Build 951. It's in my temporary folder, so your installed Kalibre hasn't been touched. All 501 core tests pass on it, but I haven't opened it or run the app tests on it.

The plan says to test the app GitHub makes, so this is your choice:

- **Use the one here (my pick):** I can start the 41 checks straight away. The one difference is that this Mac's build tools are a different version from GitHub's, which could in principle change the tiniest digits of the sound. Once GitHub's app exists, I'd repeat the most exact checks on it (nulls, sample rate conversion and dither), and the report would say which app each result came from.
- **Wait for GitHub's:** everything is tested on the exact app people would download, but I can't say when that will be.

If you choose the one here, I'll need the Mac to myself while I drive Kalibre. Please save and close any Kalibre you have open first. macOS may also ask you to approve a permission or two at the start.

## You (2026-12-23 21:37)

Use the one here

## Claude (2026-12-23 21:37)

- *mcp__ccd_turn__update_plan*: I'll run the 41 audio checks on the app built here, in a song of its own, and report before fixing anything.
- *ToolSearch*: computer-use
- *Bash*: Check whether Kalibre is open and read the notes on driving it
- *Bash*: Read how agents drive Kalibre
- *Bash*: See how settings folders and the agents' door work
- *Bash*: Read what scripts can do
- *Bash*: Find the export code and what the guide promises
- *Bash*: Read the export tool, the guide's export section and current settings
- *Bash*: Read how songs are written to disk
- *Bash*: See how a song's opened, how agents are let in, and the Mac's audio outputs
- *Bash*: Read the export settings and queue code
- *Bash*: Read the song's parts so test songs can be written
- *Bash*: Read how the export and its queue pick rate, depth and dither
- *Bash*: Look at how a real song file stores its devices
- *Bash*: Read the renderer: its rate, depth, dither and loudness
- *Bash*: Find how Kalibre's own devices are named in a song
- *Bash*: Read the export writer, dither and Kalibre's device names
- *Bash*: See device entries and a whole audio clip in an existing song

## Claude (2026-12-23 21:38)

I've got what I need. Now I'm writing the test songs, with each check in its own stretch of the timeline.

- *Bash*: Write the test songs and copy the settings into a separate folder
- *mcp__computer-use__request_access*: Drive the Build 951 test copy of Kalibre through the audio checks
- *Bash*: Open the test copy with the first test song
- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 21:39)

It opens with your song list untouched and the test song loaded. Next I'll set its sample rate to 48 kHz.

- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 21:40)

Already something to check: after the rate change the waveforms stop short of their clips' ends, by the ratio of 44.1 to 48. This export will show whether that's only the drawing or the sound too.

- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 21:40)

Meanwhile I'll write the checker that compares each stretch with what it should be.

- *mcp__computer-use__computer_batch*: 
- *Bash*: Write the checker and compare the first export with its sounds

## Claude (2026-12-23 21:41)

At 48 kHz, every null comes out completely silent, and the volumes are right. The short waveforms are only a drawing fault: the sound under them is exact. Formats next.

- *Bash*: Compare the two exports and open the formats song
- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 21:41)

My test file had the year written the wrong way, so Kalibre rightly refused it. I'll fix that, and write the resampling, warping and pitch songs too.

- *Bash*: See how warp markers and sampler settings are stored
- *mcp__computer-use__computer_batch*: 
- *Bash*: Decode the devices' saved settings
- *Bash*: Look at the sampler's and drums' saved settings
- *Bash*: Mend the test song's year and open it

## Claude (2026-12-23 21:41)

Now I'll run the formats queue, 20 exports in one go. The panel should remember the folder.

- *mcp__computer-use__computer_batch*: 
- *Bash*: Write the resampling, warping and pitch songs

## Claude (2026-12-23 21:42)

The panel opens in each song's own folder, which suits me. Exporting there.

- *mcp__computer-use__computer_batch*: 
- *Bash*: List the exports and read their headers with ffprobe and afinfo

## Claude (2026-12-23 21:43)

Two exports failed: AIFF and FLAC at 32-bit, each leaving an empty file behind. The rest have the right headers. Now their sound:

- *Bash*: Measure each format's sound, its dither, the MP3 and the loudness exports

## Claude (2026-12-23 21:43)

Dither is exactly right at 16 bits, and all three loudness targets land on the number. The MP3 needs a comparison, so I'll encode the same sound with LAME. Meanwhile the over-full-scale song exports.

- *Bash*: Open the over-full-scale song, and compare the MP3 with LAME's
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the over-full-scale exports
- *mcp__computer-use__computer_batch*: 
- *Bash*: Line the MP3 up properly and measure it again
- *Bash*: Work out what the MP3 does with sound at and over full scale
- *Bash*: Write and open a song of loud tones, an 808 and real music
- *mcp__computer-use__computer_batch*: 
- *Bash*: Find the real mix and write the loud song again
- *mcp__computer-use__computer_batch*: 
- *Bash*: Open the loud song and write its checker
- *mcp__computer-use__computer_batch*: 
- *Bash*: Compare the loud MP3 with the mix and with LAME's
- *mcp__ccd_turn__update_plan*: 3
- *Bash*: Open the resampling song and write its checker
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the conversions at 48 kHz and open the warping song

## Claude (2026-12-23 21:46)

Resampling is excellent: every tone is exact, and what it adds sits 131 dB or more below. That's better than ffmpeg and level with the Mac's own converter. Warping next.

- *mcp__computer-use__computer_batch*: 
- *Bash*: See what the guide says of transposing, and write the warping checker
- *Bash*: Measure every way of warping at every speed

## Claude (2026-12-23 21:48)

Some of these look like my own measuring: clips land on the beat grid, and my stretches don't quite. Before believing "sound after the end", I'll look at the samples themselves.

- *Bash*: Look at the clicks and clip ends directly

## Claude (2026-12-23 21:48)

That's settled: nothing plays past a clip's end. My checker was up to 12 samples off the beat grid. Lined up properly:

- *Bash*: Measure warping again on the beat grid, and see what's been written about it
- *mcp__computer-use__computer_batch*: 
- *Bash*: See what transposing sets, and measure pitch, voice and texture
- *Bash*: See what the Transpose menu does to an unwarped clip, and tidy up large files

## Claude (2026-12-23 21:50)

Next: samplers and drums, warp markers, tempo changes, and a real little song for the stems, tails and loops.

- *Bash*: Read the sampler's and drums' settings and defaults
- *Bash*: Write the players, joins, tempo and full-song tests and open the first
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the samplers and drums, and open the joins song
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure markers, loops and splits, and open the tempo song
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure whether every click lands on its beat through tempo changes
- *Bash*: Look at beat 12, and split stretched clips with Kalibre's own Split

## Claude (2026-12-23 21:53)

That's a real one: the drum note on beat 12 never plays. It falls exactly on the edge between two blocks of audio, so I'll count how often this happens at everyday tempos.

- *Bash*: Count lost notes at everyday tempos, and measure the splits
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Export the right songs and count lost notes

## Claude (2026-12-23 21:55)

No losses at steady tempos. The lost one came after a tempo change, so I'll try many round-number tempo changes. There may be more save questions queued up, so I'm checking for those too.

- *mcp__computer-use__computer_batch*: 
- *Bash*: Write songs with many round tempo changes, and find how notes are placed in blocks

## Claude (2026-12-23 21:55)

The save questions are cleared. Next, the songs with many round tempo changes, while I read how notes get placed in blocks.

- *ToolSearch*: select:mcp__computer-use__computer_batch,mcp__computer-use__request_access,mcp__computer-use__open_application
- *mcp__ccd_turn__update_plan*: 4
- *Bash*: Read how notes are placed in blocks

## Claude (2026-12-23 21:55)

The cause is visible in the code. When one block's end and the next block's start differ by a hair's rounding, a note exactly on the edge gets skipped by both. Now I'll measure how often it happens.

- *mcp__computer-use__computer_batch*: 
- *Bash*: Export songs with many tempo changes and count lost notes

## Claude (2026-12-23 21:56)

One note in about 16,000, but it's the same note every time. Next, the full song with real plug-ins: stems, tails, loops and loudness.

- *Bash*: Open the full test song and check it loaded
- *mcp__computer-use__computer_batch*: 
- *Bash*: List what the song exported

## Claude (2026-12-23 21:57)

Stems That Add Up made no stem for Voice, though it was exported under Every Track. Measuring what that means:

- *Bash*: Measure mix, tail, loop, stems and loudness of the full song

## Claude (2026-12-23 21:57)

The Voice track is silent in every export. That's probably my test song: I need to check which units a volume line uses. I'm also checking how returns get exported.

- *Bash*: Read automation units and how every-track and stems exports are made
- *Bash*: See which tracks change from one export to the next
- *mcp__computer-use__computer_batch*: 
- *Bash*: Correct the test song, add a plain version, and read the peak-limited loudness exports
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the plain version's mix, stems, tail and loop
- *Bash*: Look closely at the tail's end, the loop's seam and the stems' sum

## Claude (2026-12-23 21:59)

Stems add up to the mix exactly (−150 dB), and with Kalibre's own devices two exports are the same to the bit. Next the loop's seam with a steady tone, then the full song with the plug-ins again.

- *Bash*: Make and open a steady tone song for the loop's seam
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the seam and loop points, and open the full song again
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the full song with its plug-ins
- *Bash*: Check nothing leaks from one export into the next, and how other rates are made

## Claude (2026-12-23 22:01)

Nothing leaks from one export into the next; the reverb and echo plug-ins vary by themselves. Now the other sample rates.

- *Bash*: See how an export's sample rate is chosen, and open the rates song
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Export the rates song at 44.1 kHz
- *mcp__computer-use__computer_batch*: 
- *Bash*: Export at the higher rate and measure both

## Claude (2026-12-23 22:01)

Resampling is excellent at every rate. The only thing wrong at 96 kHz is the drawn waveform, which stops halfway. Now the nulls at 96 and 44.1 kHz.

- *Bash*: Open the nulls song at 96 kHz
- *mcp__computer-use__computer_batch*: 
- *Bash*: Check the nulls at 96 kHz
- *Bash*: Compare the 96 kHz mix with the 48 kHz one, and tidy up
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Check nulls at 44.1 kHz, and make and open an hour-long file
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the hour-long export

## Claude (2026-12-23 22:04)

The hour-long file plays in time to the exact sample, first click to last. Next up: bouncing, freezing, and what's actually heard.

- *Bash*: List what the test app can be asked to do, and look at a test program's crash report

## Claude (2026-12-23 22:05)

The crash report is from a test that crashes on purpose, so nothing's wrong there. Now bouncing and freezing.

- *Bash*: Find how bouncing and freezing are reached
- *Bash*: Reread the plan's checks and the song maker
- *Bash*: Read how freezing, bouncing and track-to-track recording work
- *Bash*: Read the track model for inputs, polarity and delay
- *Bash*: Look for recording one track from another
- *Bash*: Make and open the bounce and freeze song
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__open_application*: Kalibre
- *mcp__computer-use__computer_batch*: 
- *Bash*: Make sure only the test app is running
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 22:06)

Freezing works. One misleading thing, though: a frozen track's device says in red that it "isn't installed, or didn't load". Freezing the rest:

- *mcp__computer-use__computer_batch*: 
- *Bash*: Keep the first exports aside and find the frozen files
- *mcp__computer-use__computer_batch*: 
- *Bash*: Compare the frozen song with the live one

## Claude (2026-12-23 22:07)

Frozen tracks match to the bit, except for two: a track with Track Delay, and a long tail. Looking closer:

- *Bash*: See what freezing does to a delayed track and a long tail

## Claude (2026-12-23 22:07)

Found two. Freezing a track with Polarity turned over loses the polarity, and a frozen track's tail is cut. Reading why, then bouncing.

- *Bash*: Read how a track is rendered for a freeze or bounce
- *mcp__computer-use__computer_batch*: 
- *Bash*: Check which way up each version is
- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 22:07)

A frozen track has its polarity turned twice, so it comes out the wrong way up. That matters for a mic pair. Now the bounces:

- *mcp__computer-use__computer_batch*: 
- *Bash*: Find how to choose several clips at once
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Compare the bounced song with the live one
- *Bash*: See if the instruments' bounces are one sample off
- *mcp__computer-use__computer_batch*: 
- *Bash*: Check a frozen track after changing the rate
- *mcp__computer-use__computer_batch*: 
- *Bash*: Read how each player changes a sound's speed
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: Read what's known about the Sampler, and measure the mix's loudness

## Claude (2026-12-23 22:09)

Now playing it for 17 seconds to compare the Loudness panel with the file (−13.9 LUFS, −0.1 dB peak):

- *mcp__computer-use__computer_batch*: 
- *Bash*: See which plug-ins your 23 December song uses (reading only)

## Claude (2026-12-23 22:10)

The Loudness panel agrees with the file: −13.9 LUFS and −0.1 dB peak in both. Now a copy of your 23 December song, with your real plug-ins.

- *Bash*: Copy your song into the test folder and open the copy
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: 
- *Bash*: See how the exports are getting on

## Claude (2026-12-23 22:12)

Exporting steadily. While it finishes, I'll check what's done so far.

- *Bash*: Measure the real song's exports
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the stems and which tracks vary
- *mcp__computer-use__computer_batch*: 
- *Bash*: See what the stems' extra file holds, then delete the big exports
- *mcp__computer-use__computer_batch*: 

## Claude (2026-12-23 22:14)

"The Rest" is worth knowing about: with plug-ins that play differently each time, it's as loud as the mix. And the Loop clips draw no waveform. Checking why:

- *Bash*: Look at the clip whose waveform isn't drawn
- *mcp__computer-use__computer_batch*: 
- *Bash*: Find how the arrangement's waveforms are read
- *Bash*: Read how the arrangement draws a waveform
- *Bash*: Try a clip whose file is in the song's own folder
- *mcp__computer-use__computer_batch*: 
- *mcp__computer-use__computer_batch*: True
- *Read*: /Users/kal/Documents/Kalibre Share/Kalibre-git/docs/uat/2026-12-23/01-the-song.jpg
- *mcp__ccd_turn__update_plan*: 5
- *Bash*: Check loudness exports are dithered once, and find the fade
- *mcp__computer-use__computer_batch*: 
- *Bash*: Measure the 16-bit fade, and look for the MP3 fault's cause
- *Bash*: Find when the waveform fault began, and the MP3 encoder's limit

## Claude (2026-12-23 22:15)

The fade is perfect. Before I write this up, one look at whether GitHub has finally built the Mac app:

- *Bash*: Read Build 951's state once

## Claude (2026-12-23 22:15)

GitHub never got a Mac for Build 951 again: a third time, cancelled after 15 minutes of waiting. So these results stand on the app built here. Making the report's pictures and a short sound example:

- *mcp__ccd_turn__update_plan*: True
- *Bash*: Make the report's pictures
- *Read*: /Users/kal/Documents/Kalibre Share/Kalibre-git/docs/uat/2026-12-23-audio/1-mp3-808.png
- *Read*: /Users/kal/Documents/Kalibre Share/Kalibre-git/docs/uat/2026-12-23-audio/2-waveform-missing.png
- *Read*: /Users/kal/Documents/Kalibre Share/Kalibre-git/docs/uat/2026-12-23-audio/3-waveforms-after-rate-change.png
- *Bash*: Cut the two short sound examples

## Claude (2026-12-23 22:16)

That picture shows the MP3 fault plainly. Now I'll put the output rate back to 44.1 kHz, close the test app, and write the report.

- *mcp__computer-use__computer_batch*: 
- *Bash*: Check everything's put back, tidy up, and see which notes to update
- *Bash*: Close the test app and write the report

## Claude (2026-12-23 22:17)

Correcting a few lines against my measurements, then updating the notes, backing up the chat and pushing.

- *Bash*: Correct the report, update the notes and back up the chat
- *Bash*: Commit the report and push it to the branch
- *SendUserFile*: /Users/kal/Documents/Kalibre Share/Kalibre-git/docs/uat/2026-12-23-audio/1-mp3-808.png, /Users/kal/Documents/Kalibre Share/Kalibre-git/do...
- *mcp__ccd_turn__wrap_up*: The audio and export UAT is done and its report is pushed: nulls, volumes, sample rates and dither are right, and 22 things were found, f...

## Claude (2026-12-23 22:17)

The audio UAT is finished. Kalibre's core sound is right, but I found 22 things wrong around it, five of them serious. I haven't fixed anything yet.

**What's right**
- **Nulls:** sine waves and every other test sound cancel to complete silence, through folders, returns, bypassed plug-ins and splits.
- **Volumes:** faders, clip gain, sends and folders are within a thousandth of a dB. The Loudness panel agrees with an outside meter.
- **Sample rates:** exports at 44.1, 48 and 96 kHz are exact. A 65-minute file stays in time to the sample, and resampling is cleaner than ffmpeg's.
- **Dither:** it's the right size and kind, and added only once.
- **Repeat exports:** the same song exports to the same file, unless a plug-in plays differently each time.

**The serious ones**
1. **MP3s of loud, deep bass come out garbled.** A full-scale 808 is badly broken; the picture and both sounds are attached. The music I tried was fine. Until it's fixed, export a WAV and make the MP3 in another program.
2. **Kalibre Sampler sounds duller and grittier than the sample you load.** Drums and Drum Pads are clean.
3. **A note can go missing at a tempo change.** It was 1 in about 23,000, but always the same note.
4. **Freezing a track with Polarity (Ø) on turns the polarity back over.** That thins out a pair of mics on one source.
5. **Bounce in Place loses the track's volume line.**

**Also worth knowing**
- Freeze and Bounce in Place cut long tails after 4 seconds.
- Splitting a stretched clip leaves a click, except with Repitch and Beats.
- Some clips draw no waveform in the arrangement, such as the Loop track in "UAT 23 December". They still play.
- AIFF and FLAC are offered at 32-bit, but the export fails.

**How it was tested**
- **GitHub's Mac app:** GitHub never gave Build 951 a Mac, for the third time, so all of this is from the app built here. I'll repeat the nulls, resampling and dither on GitHub's version once there is one.
- **Not tried:** recording, surround, modulators and Several at Once. The Clip Launcher and the browser's preview weren't measured.
- **Your Mac:** the output is back at 44.1 kHz, and your own songs and settings weren't touched.

I'd fix all 22, starting with the MP3s. The full list, with every check, is in [the report](/Users/kal/Documents/Kalibre%20Share/Kalibre-git/docs/uat/2026-12-23-audio/README.md).

## You (2026-12-23 22:26)

Fix all 22. Can we add new features too: option in File menu to have newly added tracks have randomly generated names made up of two words. Off by default.

Predictive midi using the generative midi engine (I believe from Good Idea): when entering notes in the piano roll, the rest of the sequence will be suggested as darker midi notes - the user can select tab to confirm the notes, press Option + Tab (Alt + Tab on Windows) to generate a new idea. Predictive midi will be off by default and needs to be turned on in a menu. 

Option in the View menu to have the user's currently selected track double the standard height when selected, selecting another track will enlarge that track instead and return the previous one to its previous height. Off by default

## Claude (2026-12-23 22:26)

- *mcp__ccd_turn__update_plan*: I'll fix all 22 findings, each from a test that fails first, then add the three new options, all off by default.
- *Bash*: Read the MP3 encoder, its tests and its decision record
- *Bash*: Read the encoder's filter bank, transform and quantiser
- *Bash*: Read the rest of the quantising loops
- *Bash*: Read the frame writer and see who uses shine's way

## Claude (2026-12-23 22:26)

I'll compile the encoder on its own, with a counter for sums that go past what 32 bits can hold.

- *Bash*: Look for overflow inside the MP3 encoder on loud tones
*(Interrupted, 2026-12-23 22:26: Claude stopped there, before doing any of it.)*

