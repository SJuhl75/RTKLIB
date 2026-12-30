# Ergebnisse — 4-h-Lauf KARL00DEU0 (30.12.2026)

Testaufbau: KARL00DEU0, 1 Hz, **09:01–13:01 UTC** (14 386 Epochen),
PPP-static (`work_ref.ini`: ionosphärenfrei, ZTD+Gradient, `sateph` = SSR,
GPS+Galileo, elmask 5°). Korrekturquellen: unser SSRZ→RTCM-Strom
(`BKG-SSRZ-BRST-DE`) gegen `SSRA00CNE1` (IGS-SSR/CNES).

## Median über die letzten 25 min (Meter, gegen Referenz)

| Arm | Epochen | dN | dE | dU | σ(N,E,U) |
|---|---|---|---|---|---|
| SSRZ→RTCM | 14 376 | +1,169 | +0,770 | +0,178 | 2,0 / 2,3 / 3,8 cm |
| SSRA00CNE1 | 14 395 | +0,703 | +0,666 | +0,026 | 0,2 / 0,4 / 0,1 cm |
| **Differenz SSRZ − CNES** | | **+0,47** | **+0,10** | **+0,15** | |

!!! warning "Referenz noch ohne Rahmentransformation"
    Der gemeinsame Offset (~0,7 m N / 0,67 m E) stammt aus der
    ETRF2000→ITRF2020-Umrechnung der Referenzkoordinaten, die hier noch nicht
    angewandt ist. Der *relative* Vergleich (gleiche Referenz und Konfiguration)
    ist davon unabhängig: der SSRZ-Arm streut ca. 10× stärker als CNES
    (2–4 cm gegen 0,2–0,4 cm) und liegt +0,47 m nördlich.

## Weitere Punkte (in Arbeit)

- PPP-AR-Konvergenz (Fork vs. PRIDE-PPPAR)
- Ionosphäre: GVI (ZM006/1264/4076) + RSI (ZM005/4093) + Gitter (ZM003/4091)
- Troposphäre: Gitter (ZM004/4092) und regionale Polynome (ZM007)
- DAB- gegen NTRIP-Transport (Lücken, Latenz)

*Stand: 30.12.2026*

