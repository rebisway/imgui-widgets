# API

En-tête : `include/imgui_widgets.h`, espace de noms `imgui_widgets`. Chaque widget retourne vrai quand l'utilisateur a modifié la valeur pendant l'image.

## Formulaire
- `bool begin_form(const char* id, float label_width = 190)` : ouvre une table ImGui à deux colonnes. Si elle retourne faux, sauter les lignes et ne pas appeler `end_form`.
- `void end_form()`
- `void row(const char* label)` : ouvre une ligne, écrit le libellé (vide = rien) et fait remplir la colonne du champ au prochain élément.

## Valeurs
- `bool input(id, std::string& text, const char* hint = "")` : texte de toute longueur.
- `bool number(id, double& value, float speed, double lo, double hi, const char* format = "%.1f", const char* unit = nullptr)` : glisser ou saisir ; `unit` est ajoutée à la valeur affichée.

## Hérité ou défini
Une case dit si la propriété est définie ; la décocher la remet à `std::nullopt`. `fallback` est la valeur donnée à la coche. `inherited` (optionnel) s'affiche en grisé tant que la propriété n'est pas définie.
- `bool optional_number(id, std::optional<double>&, double fallback, float speed, double lo, double hi, const char* format = "%.2f", const char* unit = nullptr, const char* inherited = nullptr)`
- `bool optional_text(id, std::optional<std::string>&, const char* fallback, const char* inherited = nullptr)`
- `bool optional_flag(id, std::optional<bool>&, const char* inherit, const char* yes, const char* no)` : trois états dans une liste ; les trois arguments sont les libellés.

## Choix
- `bool combo(id, int count, const std::function<const char*(int)>& name_of, int& index, const char* none_label = nullptr)` : `index` vaut -1 sans choix ; `none_label` ajoute cette entrée.
- `bool combo(id, const std::vector<std::string>& items, int& index, const char* none_label = nullptr)`
- `bool combo(id, const std::vector<std::string>& items, std::string& value, const char* none_label = nullptr)` : modifie la chaîne elle-même ; une valeur hors liste est affichée telle quelle ; l'entrée « aucun » la vide.

## Listes dont les lignes bougent
- `enum class RowAction { None, Up, Down, Remove }`
- `RowAction row_actions(int index, int count)` : trois petits boutons (`^`, `v`, `x`) ; Haut est désactivé sur la première ligne, Bas sur la dernière. À appeler entre `PushID(index)` et `PopID()`.
- `template<class T> bool apply(std::vector<T>& list, int index, RowAction action)` : déplace ou supprime la ligne ; vrai si le vecteur a changé. Après un changement les indices ont bougé : sortir de la boucle et redessiner à l'image suivante.
