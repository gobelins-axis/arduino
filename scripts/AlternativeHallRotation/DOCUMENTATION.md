Le contrôleur est composé de deux casques qui s'ouvrent et se ferment. Votre jeu peut lire la position de chacun.

## Fonctionnement des capteurs

Chaque casque contient un aimant et un capteur de rotation magnétique (AS5600). Quand le casque s'ouvre ou se ferme, le capteur mesure l'angle de l'aimant.

La carte convertit cet angle en une valeur `progress`, de `0` (ouvert) à `1` (fermé).

## Données envoyées

La carte envoie un message par casque, presque 20 fois par seconde :

```text
type:alternative__key:casque1__raw:2674.00__angle:235.02__progress:0.500
```

Votre jeu le reçoit sous forme d'objet, dont toutes les valeurs sont des chaînes de caractères :

| Champ      | Exemple     | Description                                     |
| ---------- | ----------- | ----------------------------------------------- |
| `key`      | `"casque1"` | Le casque concerné : `casque1` ou `casque2`     |
| `raw`      | `"2674.00"` | Valeur brute du capteur, de 0 à 4095            |
| `angle`    | `"235.02"`  | Valeur du capteur en degrés                     |
| `progress` | `"0.500"`   | De `0` (ouvert) à `1` (fermé)                   |

La plupart des jeux n'ont besoin que de `key` et `progress`.

## Utilisation dans votre jeu

```js
import Axis from "axis-api";

const controller = Axis.getAlternativeController("casque");

controller.addEventListener("message", (e) => {
    const progress = Number(e.data.progress);

    if (e.data.key === "casque1") {
        // Utiliser la valeur du casque 1
    }

    if (e.data.key === "casque2") {
        // Utiliser la valeur du casque 2
    }
});
```

**La valeur `progress` n'est pas parfaitement précise.** Elle peut s'arrêter à `0.02` ou `0.97` au lieu de `0` ou `1`. Gardez donc une marge : testez `progress > 0.9` pour un casque fermé et `progress < 0.1` pour un casque ouvert.
