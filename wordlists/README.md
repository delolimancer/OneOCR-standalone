# Word lists

These two files hold word and character frequencies. The optional modes `--best` and `--lexicon` use them to settle
doubtful characters. The default mode never opens them. They contain no text, no image data and nothing from Microsoft's model.

**They are not covered by the project's MIT license.** Each file keeps the license of its source data.

| File | Content | License |
|---|---|---|
| `lexicon.oolx` | 1,449,463 words of 27 languages written in Latin letters, with a frequency per language | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) |
| `wordseq.oolx` | How often one English word or Vietnamese syllable follows another, and one Japanese or Chinese character follows the one or two before it | [ODC-BY 1.0](https://opendatacommons.org/licenses/by/1-0/) |

## `lexicon.oolx`

Adapted from the data files of [wordfreq](https://github.com/rspeer/wordfreq) 3.1.1 by Robyn Speer, which may be
redistributed under the Creative Commons Attribution-ShareAlike 4.0 license. This file is distributed under the same license.

**Changes:** rare words left out, words split at apostrophes, only words made of the Latin letters the recognizer can
output kept, frequencies rounded to a tenth of a natural-log unit, and everything packed into one compact tree.

**Languages:** English, French, Spanish, German, Italian, Portuguese, Dutch, Vietnamese, Catalan, Czech, Danish, Finnish,
Filipino, Croatian, Hungarian, Indonesian, Icelandic, Lithuanian, Latvian, Malay, Norwegian Bokmål, Polish, Romanian,
Slovak, Slovenian, Swedish and Turkish.

wordfreq asks that its sources be credited:

- [Google Books Ngrams](https://books.google.com/ngrams) and Google Books Syntactic Ngrams
- The Leeds Internet Corpus, from the University of Leeds Centre for Translation Studies
- [Wikipedia](https://www.wikipedia.org), the free encyclopedia
- [ParaCrawl](https://paracrawl.eu), a multilingual web crawl
- [OPUS OpenSubtitles 2018](http://opus.nlpl.eu/OpenSubtitles.php), whose data originates from the [OpenSubtitles](http://www.opensubtitles.org/) project
- The SUBTLEX word lists SUBTLEX-US, SUBTLEX-UK, SUBTLEX-CH, SUBTLEX-DE and SUBTLEX-NL, created by Marc Brysbaert et al.
  SUBTLEX is freely available data: <http://crr.ugent.be/programs-data/subtitle-frequencies>
- OSCAR, Twitter and Reddit text, as compiled by [Exquisite Corpus](https://github.com/LuminosoInsight/exquisite-corpus)

## `wordseq.oolx`

Contains information from [FineWeb](https://huggingface.co/datasets/HuggingFaceFW/fineweb) (English) and
[FineWeb-2](https://huggingface.co/datasets/HuggingFaceFW/fineweb-2) (Japanese, Chinese and Vietnamese) by Hugging Face, which are made
available under the Open Data Commons Attribution License (ODC-BY) 1.0. Both are built from
[Common Crawl](https://commoncrawl.org). The file holds counts turned into probabilities, not the text itself.

## Where the engine looks for them

1. The files that `ONEOCR_LEXICON_FILE` and `ONEOCR_SEQUENCE_FILE` name, if these variables are set
2. The model folder
3. The folder of the OneOCR library or program
4. `wordlists/` inside that folder, or next to it (the layout of the desktop packages)

The browser SDK loads them from `wordlists/` next to `sdk.js`, and only when `best` or `lexicon` is on.

Without `lexicon.oolx`, turning on `best` or `lexicon` returns an error. Without `wordseq.oolx`, both still work and use the word list alone.
