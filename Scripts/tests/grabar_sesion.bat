@echo off
rem Abre keeper en /Game/proto con paso de tiempo fijo (60 Hz) para grabar una sesion que despues se repite exacta.
rem Tecla de la tilde (la del acento) = empieza / termina la grabacion. Se guarda en Saved\Recordings\sesion_<fecha>.rec
rem Si la tecla no responde: abri la consola, escribi  cg_recordKeyLearn 1 , apreta la tecla, anota el "codigo" que
rem aparece y escribi  cg_recordKeyCode <codigo> . Tambien se puede usar  cg_record start  y  cg_record stop .
start "" "D:\Program Files\Epic Games\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe" "D:\Unreal Projects\keeper\keeper.uproject" /Game/proto -game -windowed -ResX=1600 -ResY=900 -UseFixedTimeStep -FPS=60 -log=grabacion.log -ExecCmds="t.MaxFPS 60"
