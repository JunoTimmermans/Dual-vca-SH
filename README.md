# Dual Vca

(In de code heet het project nog Tweespan.)

Compressor met twee discrete VCA-trappen (VST3, AU en losse app voor macOS).

Signaalpad: trap A en B (serie, parallel of A = mid / B = side) > trafo-kleur met oversampling > mix > output.

Ratio, attack en release klikken in vaste standen; houd Shift ingedrukt of typ een waarde voor alles ertussenin.
"Two-stage" laat 80% van de reductie snel los en de rest in ruim een seconde. De Release-knop doet dan niets.

## Bouwen en installeren

    cmake -B build -DCMAKE_BUILD_TYPE=Release -DTWEESPAN_INSTALL=ON
    cmake --build build -j 8

Met `TWEESPAN_INSTALL=ON` komen de plugins in `~/Library/Audio/Plug-Ins`.

## Tests

- `Tests/DspTests.cpp`: metingen aan de DSP-kern, zonder framework.
- `Tests/PluginTests.cpp`: de volledige plugin (doel `TweespanTests`).

JUCE 9.0.7 staat in `External/JUCE` en valt onder AGPLv3 of een JUCE-licentie; bekijk dat voordat je de plugin verspreidt.
