# imgui-widgets

Des widgets pour [Dear ImGui](https://github.com/ocornut/imgui), en trois bibliothèques statiques :

- **imgui_widgets** : des widgets de saisie pour les formulaires : lignes libellé/champ, chaînes de toute longueur, nombres avec unité, propriétés qui peuvent rester à une valeur héritée, listes dont les lignes se déplacent ou se suppriment.
- **imgui_md** ([imgui-md](imgui-md/README.md)) : un rendu Markdown basé sur md4c : titres, listes, tableaux, code, images flottantes à gauche ou à droite, diagrammes, et un canevas zoomable où les lignes se coupent aux mêmes mots quelle que soit l'échelle.
- **imgui_prose** ([imgui-prose](imgui-prose/README.md)) : un éditeur de texte suivi : retour à la ligne aux mots, passages colorés (orthographe, grammaire, syntaxe), caractères invisibles rendus visibles, coupure des lignes en écriture d'Asie orientale, marques dans la marge, défilement synchronisé de deux éditeurs en regard paragraphe par paragraphe.

English: [README.md](README.md) · API : [docs/api.fr.md](docs/api.fr.md)

- Windows, Linux, macOS (C++17 pur au-dessus d'ImGui, aucun code de plateforme).
- Mode immédiat : chaque widget reçoit un id, retourne vrai quand l'utilisateur a modifié la valeur, ne garde aucun état.
- Compagnon de [imgui-app](https://github.com/rebisway/imgui-app), utilisable avec n'importe quelle installation d'ImGui.

| Formulaires (`imgui_widgets`) | Markdown (`imgui_md`) |
| --- | --- |
| ![Formulaires](docs/images/forms.png) | ![imgui-md](docs/images/imgui-md.png) |

![imgui-prose : deux éditeurs qui défilent ensemble, fautes soulignées, paragraphe modifié surligné](docs/images/imgui-prose.png)

*imgui-prose : deux éditeurs qui défilent ensemble, les fautes soulignées, le paragraphe modifié à droite surligné des deux côtés.*

## Compilation

```cmake
add_subdirectory(third/imgui-widgets imgui-widgets)   # après imgui-app, ou fixer IMGUI_WIDGETS_IMGUI_DIR au dossier d'ImGui
target_link_libraries(app PRIVATE imgui_widgets imgui_md imgui_prose)
```

L'exemple et les démos utilisent [imgui-app](https://github.com/rebisway/imgui-app), pris dans `../imgui-app` (`IMGUI_WIDGETS_APP_DIR`) :
`cmake -S . -B build -DIMGUI_WIDGETS_EXAMPLE=ON`, puis `imgui_widgets_example --script example/demo.txt`, `imgui_md_demo imgui-md/demo/sample.md` ou
`imgui_prose_demo imgui-prose/demo/sample.txt`. Les démos utilisent les polices DejaVu de `fonts/`.

## Utilisation

```cpp
#include "imgui_widgets.h"
namespace w = imgui_widgets;

if (w::begin_form("##style"))
{
    w::row("Nom");         w::input("##name", style.name);
    w::row("Taille");      w::optional_number("##size", style.size, 10.5, 0.1f, 6, 30, "%.2f", "pt", "10,50 pt (hérité)");
    w::row("Basé sur");    w::combo("##base", names, style.based_on, "(aucun)");
    w::end_form();
}
for (int i = 0; i < (int)rules.size(); i++)
{
    ImGui::PushID(i);
    const w::RowAction action = w::row_actions(i, (int)rules.size());
    ImGui::PopID();
    if (w::apply(rules, i, action))
        break;                                           // les lignes ont bougé : redessiner à l'image suivante
}
```

## Limites

- Les widgets gardent l'apparence d'ImGui ; le style se règle par le style ImGui.
- Les textes de l'interface (libellés, indications) viennent de l'appelant ; la bibliothèque n'en contient pas.

## Licence

MIT (voir [LICENSE](LICENSE)). md4c est sous MIT (`imgui-md/third/md4c`), les polices DejaVu ont leur propre licence libre (`fonts/LICENSE-DejaVu.txt`).
