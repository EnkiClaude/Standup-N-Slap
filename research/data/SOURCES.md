# Reference corpus: source search log

Search done 2026-12-09 from the cloud session. The session's network goes through an egress
proxy that allows only some hosts. A blocked host fails at once with
`curl: (56) CONNECT tunnel failed, response 403` ("agent proxy: no rule or network setting
allows this host"). Every attempt is listed below so that someone with open internet
access can retry the blocked ones.

**Outcome:** about 82 MB downloaded from four freely licensed sample libraries mirrored on
GitHub: 161 files covering pizz, ghost notes, muted pizz, snap (Bartók) pizz, col legno,
and fingering and release noises. No isolated **rockabilly slap** (pull plus hand slap)
recordings could be reached. The details of each file are in `manifest.yaml`, and
`fetch_corpus.py` downloads the corpus again.

## Used sources

| Source | Host / access | Licence (verified from) | What we took |
|---|---|---|---|
| Karoryfer **Sneakybass** (`sfzinstruments/karoryfer.sneakybass` @ `cc1a67e`) | github.com (git), raw.githubusercontent.com | **CC0-1.0**. `readme.txt`: "Royalty-free for all commercial and non-commercial use. CC-0 license."; `LICENSE` is the CC0 1.0 text | 36 pluck (4 open strings × 4 round robins, 10 stopped notes × 2), 8 ghost, 10 mute, 4 fingering noise, 4 release noise. A 1958 Otto Rubner bass with Spirocore steel strings in fifths tuning (CGDA), played "very quietly", 24-bit stereo |
| **VSCO 2 Community Edition**, Solo Contrabass/Pizz (`sgossner/VSCO-2-CE` @ `4403009`) | github.com, raw.githubusercontent.com | **CC0-1.0** (`LICENSE`). `Readme.txt` asks for credit and that the samples are not sold directly | All 40 pizz samples (v1/v3 dynamics × 2 round robins) |
| **Philharmonia Orchestra** samples, double bass (mirror `skratchdot/philharmonia-samples` @ `717b7de`) | github.com, raw.githubusercontent.com | **CC BY-SA 3.0 with a no-resale-"as is" condition**. The primary site philharmonia.co.uk is blocked and the mirror has no licence file. The terms are quoted from the copy in `klem23/open_orchestra/LICENSE_phil` (2019); see the manifest. **Verify on philharmonia.co.uk when it can be reached.** | 12 single pizz notes (piano), 4 pizz phrases (p/mf/f), 1 **snap-pizz phrase (ff)**, 1 pizz glissando, 2 pizz tremolo, 10 col legno battuto. MP3 files, decoded to WAV by the fetch script |
| **Sonatina Symphonic Orchestra**, Samples/Bass `bass-piz-*` (`peastman/sso` @ `32bbdb1`) | github.com, raw.githubusercontent.com | **CC Sampling Plus 1.0** (`LICENSE`) | 30 solo-bass pizz FLACs (2 round robins). The original recording source is not documented |

The pinned commits make the URLs immutable. The sha256 of every file is in the manifest.

## Attempts log

| # | Candidate | Host tried | Result |
|---|---|---|---|
| 1 | University of Iowa MIS (double bass pizz/arco) | theremin.music.uiowa.edu | **Blocked** (proxy 403). The licence text ("may be downloaded and used for any projects, without restrictions") was read from a copy in `klem23/open_orchestra/LICENSE_uiowa`. No GitHub mirror of the double-bass files was found (GitHub search: "uiowa", "University of Iowa musical instrument") |
| 2 | Philharmonia Orchestra sound samples | philharmonia.co.uk, www.philharmonia.co.uk | **Blocked**. Used the GitHub mirror instead (see above) |
| 3 | freesound.org (CC0 slap/upright) | freesound.org, freesound.org/apiv2 | **Blocked**. The API would also need a key |
| 4 | Wikimedia Commons (double bass audio) | commons.wikimedia.org, upload.wikimedia.org | **Blocked** |
| 5 | NSynth (acoustic bass, CC BY 4.0) | download.magenta.tensorflow.org | **Blocked** |
| 5b | NSynth via TFDS on GCS | storage.googleapis.com, `gs://tfds-data/datasets/nsynth/full/2.3.3/` (gsutil) | **Reachable**, but the label list has only one acoustic-bass instrument (`bass_acoustic_000`), its source is unknown, and its notes are scattered through 1 GB (test split) to 3.2 GB (valid split) of TFRecord shards at 16 kHz with 4 s notes. **Skipped** because it exceeds the 500 MB budget for little value. It is a possible later addition (range-read the shards) |
| 5c | Magenta soundfonts / URMP | `gs://magentadata/soundfonts/`, `gs://magentadata/datasets/urmp/` | Reachable. The soundfont is a 543 MB General MIDI SF2 (licence unclear). URMP double-bass tracks are arco ensemble parts. Not used |
| 6 | Zenodo (IDMT, other datasets) | zenodo.org, zenodo.org/api | **Blocked** |
| 7 | IDMT-SMT-Bass (electric) | www.idmt.fraunhofer.de | **Blocked** (the dataset is electric bass anyway) |
| 8 | Hugging Face datasets | huggingface.co | **Blocked** |
| 9 | archive.org | archive.org | **Blocked** |
| 10 | Kaggle | www.kaggle.com | **Blocked** |
| 11 | Figshare / OSF / Mendeley Data / Edinburgh DataShare | figshare.com, osf.io, data.mendeley.com, datashare.ed.ac.uk | **Blocked** |
| 12 | Dropbox / Google Drive links | www.dropbox.com, drive.google.com | **Blocked** |
| 13 | CCRMA, MTG-UPF, AudioLabs Erlangen | ccrma.stanford.edu, mtg.upf.edu, www.audiolabs-erlangen.de | **Blocked** |
| 14 | Sample sites (Sampleswap, Musical Artifacts, Pianobook, Karoryfer, Versilian, sfzinstruments.github.io, sso.sfz.tools, orchestralsamples.org, musopen, imslp) | the respective hosts | **Blocked** |
| 15 | jsDelivr / unpkg (GitHub CDN mirrors) | cdn.jsdelivr.net, unpkg.com | **Blocked** |
| 16 | GitLab / Bitbucket / SourceForge | gitlab.com (301), bitbucket.org (200), sourceforge.net (403) | Reachable apart from SourceForge, but nothing relevant was found |
| 17 | YouTube (listening references) | www.youtube.com | **Blocked** (and could not be used under licence anyway) |
| 18 | GitHub repository search | api.github.com/search | **Works**. Queries: "double bass samples", "double bass pizzicato", "upright bass", "VSCO-2-CE", "VCSL", "sonatina symphonic orchestra", "philharmonia samples", "freepats", "rockabilly slap", "slap bass upright", "contrabass samples", "acoustic bass sfz", "bass samples cc0" |
| 19 | `sgossner/VCSL` (CC0) | github.com | Reachable. **No double bass** in the library |
| 20 | `sfzinstruments/karoryfer.ergo` (CC0) | github.com | An **electric** upright bass, so not used |
| 21 | `feross/freepats`, `freepats/*` | github.com | Reachable. GM sound set (GPL-2.0). Not inspected further: a General MIDI-grade set gives little analysis value next to the sources above |
| 22 | `hugofloresgarcia/philharmonia-dataset`, `klem23/open_orchestra` | github.com | Loader code only (no audio). `open_orchestra` gave the Philharmonia and UIowa licence texts |
| 23 | Searches for rockabilly or psychobilly slap samples on GitHub | api.github.com | **Nothing found** |

Note: GitHub's REST API (`api.github.com/repos/...`) refused per-repository calls for
repositories not attached to the session. Plain `git clone --filter=blob:none` and
`raw.githubusercontent.com` downloads worked.

## Not in the manifest: `audio/user/double-bass-1-57188.mp3`

During this session a file `research/data/audio/user/double-bass-1-57188.mp3` appeared on
disk (written 21:05 UTC; mono, 44.1 kHz, 256 kbit/s, 101 s). Neither the fetch script nor
this agent created it. Its source and licence are unknown; the file-name pattern
resembles a Pixabay download. It was analysed separately (`research/renders/user_file_report/`)
but kept **out of the manifest and the aggregated parameters** until whoever supplied it
records its source and licence here.

## How to extend the corpus (when other hosts become reachable)

1. Add entries to `manifest.yaml` with a pinned URL, the sha256, the licence quoted from
   the source, and labels. Then run `python research/data/fetch_corpus.py`.
2. Priorities, in order:
   - isolated **slap** recordings: pull click, hand-slap clack, ghost slaps; freesound
     CC0 ("upright slap", "rockabilly bass");
   - UIowa MIS double bass pizz at pp/mf/ff, which is anechoic and so ideal for T60
     and LTAS;
   - gut-string pizz (no gut-strung source was found here);
   - any close-miked jazz pizz with growl.
