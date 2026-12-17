# NAM Rack (VST3 para REAPER)

Cadena: **Input → NAM (.nam, incl. A2) → EQ paramétrico (4 bandas) → Output**,
y desde la salida del EQ, **Delay ‖ Reverb en paralelo** que se suman a la señal seca.

## Compilar
Requisitos: CMake ≥ 3.22, git, compilador C++20 (VS 2022 / Xcode / GCC 11+).
En Linux: `sudo apt install libasound2-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

CMake descarga JUCE y NeuralAmpModelerCore (con Eigen) automáticamente.
El VST3 se copia a la carpeta VST3 del sistema (COPY_PLUGIN_AFTER_BUILD).
En REAPER: Preferences → Plug-ins → VST → Re-scan.

## Notas
- Para modelos A2 hace falta un NeuralAmpModelerCore reciente (se usa la rama `main`).
  Si tu modelo usa una arquitectura no soportada, el plugin muestra el error en la barra de estado.
- No hay remuestreo: si el modelo fue entrenado a una frecuencia distinta a la del proyecto, se muestra un aviso.
- No aplica la normalización de loudness/nivel que algunos .nam incluyen: ajusta con Input/Output.
