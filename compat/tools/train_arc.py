"""Обучение регрессии прогиба ребра Studio на сечениях эллипсоидов и цилиндров.
Фиксированный слой ReLU и обучаемый линейный выход экспортируются в C++.
"""
from pathlib import Path
import numpy as np

def samples(seed, count):
    """Возвращает производные по концам хорды и относительную высоту дуги."""
    rng = np.random.default_rng(seed)
    t = rng.uniform(0, 2*np.pi, count)
    h = rng.uniform(.01, .58, count)
    h[::8] = 0
    radius = rng.uniform(.65, 1.45, count)
    def pair(u):
        return np.stack((radius*np.cos(u), np.sin(u)), axis=1)
    a, b = pair(t-h), pair(t+h)
    length = np.maximum(np.linalg.norm(b-a, axis=1), 1e-8)
    axis = (b-a)/length[:,None]
    def tilt(u):
        normal = pair(u)
        normal[:,0] /= radius**2
        return (normal*axis).sum(1)/np.linalg.norm(normal, axis=1)
    delta = pair(t)-(a+b)/2
    height = np.abs(delta[:,0]*axis[:,1]-delta[:,1]*axis[:,0])/length
    x = (-tilt(t-h)+tilt(t+h))/2
    return np.maximum(x[:,None]-np.arange(12)/16,0), height

if __name__ == '__main__':
    train, target = samples(19, 80000)
    weights = np.linalg.lstsq(train,target,rcond=None)[0]
    test, expected = samples(42, 20000)
    print('MAE / chord', np.mean(abs(test@weights-expected)), 'flat', max(abs(test[::8]@weights)))
    dest = Path(__file__).resolve().parents[1]/'goldsrc/arc_weights.inc'
    dest.write_text('// Веса прогиба из train_arc.py для интерполяции Studio.\n'+
                    ','.join(f'{v:.9f}f' for v in weights)+'\n',encoding='utf8')
