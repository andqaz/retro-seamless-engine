"""Обучение RSE Contour на разметке частей настоящих Studio MDL.
Получает поток contour_samples, экспортирует только веса для C++.
Имена моделей и костей доступны только при подготовке целевой разметки.
"""

import sys
from pathlib import Path

import torch
from torch import nn

PEOPLE = {"scientist", "barney", "gman", "hgrunt", "zombie"}
CREATURES = {"headcrab", "houndeye", "bullsquid", "islave"}
HARD = {
    "w_shotbox",
    "w_357ammobox",
    "w_weaponbox",
    "w_9mmhandgun",
    "w_9mmarclip",
    "w_9mmar",
    "w_satchel",
    "w_crossbow_clip",
    "w_357",
    "w_tripmine",
    "w_357ammo",
}
HOLDOUT = {"gman", "houndeye", "w_satchel", "w_shotbox", "w_357", "w_9mmarclip"}


def annotate(model, bone):
    """Слабая разметка по областям. Неопределённые участки исключаются."""
    if model in HARD or (model == "mil_crate" and bone in {"Wood01", "Box01"}):
        return 0
    if model in PEOPLE | CREATURES and bone.startswith(("Bip01 ", "Bip02 ")):
        part = bone.split()[-1]
        if part.startswith(
            ("Arm", "Leg", "UpperArm", "Forearm", "Thigh", "Calf", "Neck")
        ):
            return 1
        if model in CREATURES and part.startswith(("Spine", "Head")):
            return 1
        if model in {"scientist", "zombie", "gman"} and part.startswith("Spine"):
            return 1
    return None


def dataset(path):
    """Разделяет семейства до обучения, объединяя Classic и HD в одном наборе."""
    rows = {}
    for line in path.read_text(encoding="latin1").split("\n"):
        if not line:
            continue
        name, values = line.split("|", 1)
        if name.startswith("@"):
            pack, model = int(name[1:]), values
            continue
        label = annotate(model, name)
        if label is not None:
            features = tuple(map(float, values.split()))
            rows.setdefault(features, (label, pack, model in HOLDOUT))
    return torch.tensor([(*features, *data) for features, data in rows.items()])


def main():
    """Балансирует классы, проверяет семейства вне обучения и записывает веса."""
    torch.manual_seed(427)
    torch.set_num_threads(2)
    rows = dataset(Path(sys.argv[1]))
    train = rows[rows[:, 13] == 0]
    test = rows[rows[:, 13] == 1]
    model = nn.Sequential(nn.Linear(11, 24), nn.ReLU(), nn.Linear(24, 1))
    opt = torch.optim.AdamW(model.parameters(), lr=0.012)
    pos = train[:, 11].sum()
    loss = nn.BCEWithLogitsLoss(pos_weight=(len(train) - pos) / pos)
    for _ in range(64):
        for batch in train[torch.randperm(len(train))].split(256):
            opt.zero_grad()
            loss(model(batch[:, :11]).flatten(), batch[:, 11]).backward()
            opt.step()
    for pack in (1, 2):
        data = test[test[:, 12] == pack]
        pred = model(data[:, :11]).flatten() > 1.4
        print(
            pack,
            "training",
            int((train[:, 12] == pack).sum()),
            "test",
            len(data),
            "confusion",
            torch.bincount((2 * data[:, 11] + pred).long(), minlength=4).tolist(),
        )
    dest = Path(__file__).resolve().parents[1] / "goldsrc/contour_weights.inc"
    with dest.open("w", encoding="utf8") as out:
        print(
            "// Веса RSE Contour для contour.hpp, экспорт train_contour.py.", file=out
        )
        for param in model.parameters():
            for row in param.detach().reshape(-1, param.shape[-1]):
                print(", ".join(f"{float(v):.9e}f" for v in row) + ",", file=out)


if __name__ == "__main__":
    main()
