"""Обучение классификатора участков Studio и BSP для curve_gate.hpp.
Эталон задаётся типом сгенерированной поверхности до добавления погрешностей.
"""

from pathlib import Path

import torch
from torch import nn


def samples(size, seed):
    """Моделирует хорды дуг и гранёные стыки при разном шаге сетки."""
    rng = torch.Generator().manual_seed(seed)

    def uniform():
        return torch.rand(size, generator=rng)

    def noise():
        return torch.randn(size, generator=rng)

    brush = uniform() < 0.5
    curved = uniform() < 0.5
    support = uniform() < torch.where(curved, 0.76, 0.28)
    # Полууглы между нормалями граней BSP либо между касательными и хордой MDL.
    angle = 0.07 + 0.56 * uniform()
    variation = torch.where(brush, torch.where(support, 0.087, 0.036), 0.112)
    left = angle + variation * noise()
    right = angle - variation * noise()
    # Скошенные панели и обрывы кривизны у жёстких складок.
    left = torch.where(curved, left, 0.02 + 0.55 * uniform())
    right = torch.where(curved, right, left + 0.035 + 0.49 * uniform())
    a, b = left.sin().clamp(0.015, 0.78), right.sin().clamp(0.015, 0.78)
    # Отклонение нормалей от плоскости дуги, для панелей — изменение ширины.
    spread = torch.where(brush, 0.115, 0.042)
    residual = torch.where(curved, noise().abs() * spread, uniform() * spread * 4)
    return torch.stack(
        [a + b, (a - b).abs(), residual, support, brush], dim=1
    ), curved.float()


def main():
    """Проверяет на независимой выборке и сохраняет веса в порядке слоёв C++."""
    torch.set_num_threads(2)
    torch.manual_seed(132)
    model = nn.Sequential(nn.Linear(5, 16), nn.ReLU(), nn.Linear(16, 1))
    optimizer = torch.optim.Adam(model.parameters(), lr=0.025)
    for epoch in range(10):
        x, y = samples(65536, epoch)
        for inputs, labels in zip(x.split(512), y.split(512)):
            optimizer.zero_grad()
            loss = nn.functional.binary_cross_entropy_with_logits(
                model(inputs).flatten(), labels
            )
            loss.backward()
            optimizer.step()
    x, y = samples(32768, 983)
    selected = model(x).flatten() > 0.4
    for domain in (0, 1):
        mask = x[:, 4] == domain
        tp = (mask & selected & y.bool()).sum().item()
        print(
            domain,
            "precision",
            tp / int((mask & selected).sum()),
            "recall",
            tp / int((mask & y.bool()).sum()),
        )
    path = Path(__file__).resolve().parents[1] / "goldsrc/curve_weights.inc"
    with path.open("w", encoding="utf8") as out:
        print(
            "// Веса классификатора curve_gate.hpp, создаются train_curve_gate.py.",
            file=out,
        )
        for parameter in model.parameters():
            for row in parameter.detach().reshape(-1, parameter.shape[-1]):
                print(", ".join(f"{float(v):.9e}f" for v in row) + ",", file=out)


if __name__ == "__main__":
    main()
