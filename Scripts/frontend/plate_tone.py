"""Los fondos del menu se ven a traves del tono del juego, que hunde los negros. Aca esta la respuesta medida (lamina sola en pantalla contra el archivo, 2026-12-29;
rojo, verde y azul dan lo mismo) y su inversa: guardar(img, salida) escribe el archivo que hace que en pantalla se vea img (0..1, RGB)."""
import numpy as np, cv2
PANTALLA = np.array([0, 1, 2.5, 6, 13, 21, 30, 42, 54, 66, 79, 92, 200], np.float32)       # lo que se ve
ARCHIVO = np.array([18, 30, 41, 53, 65, 77, 89, 101, 113, 125, 137, 149, 249], np.float32)   # lo que hay que guardar
def guardar(img, out):
    v = np.clip(img, 0, 1) * 255; r = np.interp(v, PANTALLA, ARCHIVO) + np.random.default_rng(5).uniform(-0.5, 0.5, v.shape)
    cv2.imencode('.png', np.clip(r + 0.5, 0, 255).astype(np.uint8)[..., ::-1])[1].tofile(out); print('ok', out)
