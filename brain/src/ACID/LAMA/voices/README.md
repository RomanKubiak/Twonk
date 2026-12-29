# The ACID LAMA's recorded singers

Six small files made by [brain/tools/voices.py](../../../../tools/voices.py) from recordings of people. They hold spectral envelopes and, for the
last two, under three seconds of a noise with its vowel taken out; the recordings themselves are not in this repository.

| File | Made from | Licence |
|---|---|---|
| `soprano.voice` | VocalSet, singer `f1`: straight scales, arpeggios and long tones | CC BY 4.0 |
| `alto.voice` | VocalSet, singer `f6`, the same | CC BY 4.0 |
| `tenor.voice` | VocalSet, singer `m4`, the same | CC BY 4.0 |
| `bass.voice` | VocalSet, singer `m5`, the same | CC BY 4.0 |
| `growler.voice` | EMVD, `Singer4_DeathGrowl_Low_a`, `_i`, `_u` | CC BY 4.0 |
| `screamer.voice` | EMVD, `Singer8_BlackShriek_High_a`, `_i`, `_u` | CC BY 4.0 |

"Soprano", "alto", "tenor" and "bass" are the parts they take here, not what the data sets call the singers.

- **VocalSet**: J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo, *VocalSet: A Singing Voice Dataset*, ISMIR 2018.
  <https://zenodo.org/records/1203819>
- **EMVD**, the Extreme Metal Vocals Dataset: M. Tailleur and others, CBMI 2024. <https://zenodo.org/records/17813678>

Both are under [Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/). Changed: analysed into the
form above. Pass these files on with this one.

A singer of your own: record five vowels, dry, on several notes, and see `voices.py` without arguments.
