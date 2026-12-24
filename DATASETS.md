# Data sources and reuse

The [MIT license](LICENSE) applies to our software. The input columns retain the terms of the named providers. We release our own measurements and tabulations under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) where we hold the rights. Source-specific terms also apply to derived material, including the separate terms below for trade data. No provider endorses the index or the analysis.

## Column conventions

[columns.csv](data/columns.csv) gives sizes, checksums, query counts and sources. Each column consists of little-endian IEEE 754 binary64 values. A missing reading occupies one position and has value `+inf`. Queries compare positions, including repeated timestamps and missing entries. Conversion to elapsed time requires regular sampling.

[samples.zip](data/samples.zip) contains eight prepared columns. [frequency.delta.xz](data/frequency.delta.xz) stores a full year of grid readings, including the prefix used for Grid. The four remaining columns can be reconstructed locally using [prepare.py](scripts/prepare.py). They require three upstream sources because the two trade workloads share a prefix.

## UCI Machine Learning Repository

All six selections below use the [Creative Commons Attribution 4.0 International license](https://creativecommons.org/licenses/by/4.0/). The column selection, binary encoding, truncation and treatment of missing entries are our transformations.

| Key | Creator and source | Selection |
| --- | --- | --- |
| `air` | Song Chen (2017), [Beijing Multi-Site Air Quality](https://doi.org/10.24432/C5RK5G) | Changping PM2.5 in hourly file order, March 2013 through February 2017. Retained 774 missing positions. |
| `power` | Artur Trindade (2015), [ElectricityLoadDiagrams20112014](https://doi.org/10.24432/C58C86) | Customer MT_002, all rows from 2011 through 2014, including zeros. |
| `pam` | Attila Reiss (2012), [PAMAP2 Physical Activity Monitoring](https://doi.org/10.24432/C5NW2H) | Protocol/subject101.dat, fifth field, first wrist acceleration axis, with 1,454 missing positions. |
| `home` | Georges Hebrail and Alice Berard (2006), [Individual Household Electric Power Consumption](https://doi.org/10.24432/C58K54) | Global_active_power from December 2006 through November 2010, with 25,979 missing positions. |
| `gas` | Jordi Fonollosa (2015), [Gas Sensor Array under Dynamic Gas Mixtures](https://doi.org/10.24432/C5WP4C) | First four million records of ethylene_CO.txt, fourth field. Kept equal timestamps in file order. |
| `appliances` | Luis Candanedo (2017), [Appliances Energy Prediction](https://doi.org/10.24432/C5VC8G) | Appliances field, ten-minute observations, January to May 2016. |

## River discharge

`water` uses daily mean discharge at [USGS station 01646500](https://waterdata.usgs.gov/monitoring-location/USGS-01646500/) on the Potomac River at Little Falls. The sample covers calendar years 1931–2024, ordered by date, parameter 00060 and statistic 00003. Credit goes to the U.S. Geological Survey, National Water Information System. See the [USGS guidance on copyrights and credits](https://www.usgs.gov/information-policies-and-instructions/copyrights-and-credits).

## Great Britain grid frequency

**Supported by National Energy SO Open Data**

The National Energy System Operator publishes [System Frequency](https://www.neso.energy/data-portal/system-frequency-data) under the [NESO Open Licence](https://www.neso.energy/data-portal/neso-open-licence). `freq` contains the April 2025 readings in Hz. The case study uses all 31,622,400 one-second readings in 2024. `grid10` selects the first ten million. The annual series is stored as LZMA-compressed signed 16-bit differences in millihertz, starting from 50,000 mHz. Reconstruction preserves the binary64 column exactly.

[months.csv](data/months.csv) gives the URLs and hashes of the original 2024 files. The check uses Table 7 of the [2024 LFC Annual Report](https://www.neso.energy/document/369421/download). Month zero in [calendar.csv](results/calendar.csv) denotes the separately rounded annual total.

## Jena climate observations

`jena` is the T (degC) column of the 2009–2016 climate series from the Max Planck Institute for Biogeochemistry in Jena. Use the [TensorFlow distribution](https://www.tensorflow.org/tutorials/structured_data/time_series) specified in the registry. The script reads all 420,551 file rows in order. Obtain the source directly from its host and consult the provider before redistributing it.

## Gravitational-wave strain

`wave10` uses the first ten million entries of the H1 strain channel sampled at 4,096 Hz in the [GWTC-1 data release](https://doi.org/10.7935/82H3-HH23). The script fetches the [4,096-second HDF5 file for GW150914](https://gwosc.org/eventapi/json/GWTC-1-confident/GW150914/v3/H-H1_GWOSC_4KHZ_R1-1126257415-4096.hdf5) and reads `strain/Strain`. See the [open-data article](https://doi.org/10.1016/j.softx.2021.100658) and the [GWOSC acknowledgement instructions](https://gwosc.org/acknowledgement/).

The Gravitational Wave Open Science Center provides access on behalf of the LIGO Scientific Collaboration, the Virgo Collaboration and KAGRA. NSF funds LIGO Laboratory. The UK STFC, Max Planck Society and Lower Saxony supported construction of Advanced LIGO and construction and operation of GEO600, with additional funding for Advanced LIGO from the Australian Research Council. CNRS, INFN and Nikhef fund Virgo through the European Gravitational Observatory, with contributions from institutions in Belgium, Germany, Greece, Hungary, Ireland, Japan, Monaco, Poland, Portugal, and Spain. KAGRA receives support in Japan from MEXT and JSPS, in Korea from NRF and MSIT, and in Taiwan from Academia Sinica and NSTC.

## BTCUSDT spot trades

[Binance Vision](https://data.binance.vision/?prefix=data/spot/daily/trades/BTCUSDT/) publishes the daily files. Review the [dataset terms](https://github.com/binance/binance-public-data/blob/master/TERMS_AND_CONDITIONS.md) before retrieving them for non-commercial research. No trade feed or raw price column is hosted here. The `market10` and `market100` scripts build local prefixes of 10 million and 100 million trades in trade-ID order, beginning on 1 January 2023. Equal timestamps retain their original order. [trades.csv](data/trades.csv) records the 18 upstream files and the prefix boundary. Reading the complete set transfers about 1.51 GB of compressed files.

Trade-derived research data, including query thresholds, endpoint sets and any trade-derived tabulations, are attributed to **Binance Vision** and shared under [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/). Their use remains subject to the dataset terms. The transformation consists of prefix selection, column extraction, threshold selection and aggregation into session and performance statistics.
