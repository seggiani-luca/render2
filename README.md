#  <img src="dat/icon/default.png" width="24" height="24" /> render2

Un motore grafico e fisico sperimentale scritto da zero in C, GLAD e GLFW3.

## Funzionalità
Pipeline di rendering 3D accelerata via OpenGL:
- Programmabile via shader GLSL (con preprocessore per direttive `#include` ricorsive);
- Con supporto alle mesh in formato `.obj` (con submesh, superfici multiple, slot materiali e colori ai vertici), materiali PBR, e texture in formato `.tga` (anche con compressione RLE) e `.hdr` (Radiance HDR, con supporto allo spazio colore sRGB);
- Tipi dedicati al rendering: telecamera fisica (controlli di lunghezza focale, ISO, tempo di posa, apertura, near e far plane con esposizione automatica) e oggetti "atmosfera" (sole, luce ambientale e sfondo);
- Shading PBR completo basato su BRDF Cook-Torrance (distribuzione GGX, geometria Smith Schlick-GGX, Fresnel di Schlick) con parametri albedo, metallic, roughness ed emissione;
- Illuminazione ambientale IBL (Image-Based Lighting) da mappe equirettangolari HDR con irradianza diffusa, riflessioni speculari tramite approssimazione split-sum, skybox equirettangolare, shadow mapping, alpha clipping e tonemapping;
- Frustum culling tramite indicizzazione spaziale separata per geometria opaca e trasparente, più rendering di gizmo di debug per i nodi BVH.

Motore fisico e collisioni:
- Broadphase basata su `spatialIndex` / BVH dinamico;
- Narrowphase con algoritmi GJK + EPA per collider box (OBB) ed ellissoidi (con supporto a mesh collider in sviluppo);
- Manifold persistenti tra frame (`collisionMap`) con riduzione dei punti di contatto tramite convex hull (fino a 4 punti), pruning geometrico e warm-starting degli impulsi;
- Solver iterativo ad impulsi sequenziali (velocità lineare ed angolare) con restituzione, attrito di Coulomb e correzione posizionale con slop;
- Integrazione semi-implicita di Eulero con gravità, calcolo del tensore d'inerzia e integrazione angolare su quaternioni.

Indicizzazione spaziale:
- Struttura `spatialIndex` composta da `spatialMap` (hash map di proxy per entità) e `spatialBvh` (BVH dinamico ad AABB con euristica SAH, refitting e query su AABB, frustum e raggi);
- Buffer di eventi di modifica (`dirtEvent`) a doppio buffering per propagare creazione, modifica, spostamento e cancellazione tra le viste di scripting, fisica e rendering.

Architettura ad entità:
- Sistema flessibile ed estendibile basato su campi polimorfi (`field`) con vtable dedicate (`int`, `float`, `string`, `float2/3/4`, `mat2/3/4`, `quat`, `transform`, `camera`, `atmosphere`, `texture`, `mesh`, `material`, `script`, `shader`, `rigidBody`, `collider`);
- Gerarchia ad albero delle entità con composizione e caching delle trasformazioni (posizione, rotazione su quaternioni e scala).

Motore di scripting Scheme/Lisp integrato:
- Interprete Lisp completo sviluppato da zero con allocatore di memoria ad arena dedicato;
- Hook di ciclo di vita (`start` e `update`) con calcolo di `delta-time` e binding all'entità (`self`);
- Supporto matematico esteso direttamente da script (vettori, matrici con determinante e inversa, quaternioni ed angoli di Eulero);
- Helper di trasformazione locali (`translate`, `rotate`, `scale`) e descrittori per `transform`, `camera` e `atmosphere`;
- Manipolazione dell'albero delle entità (`find-entity`, `entity-child`, `entity-children`, `entity-parent`, `entity-name`) e accesso ai campi (`get-field`, `set-field`, `require-field`);
- Accesso in tempo reale allo stato di input di tastiera e mouse.

Interfaccia utente grafica ed editor:
- Toolkit GUI autonomo con backend OpenGL e supporto a temi visivi (Dark, Light, Neo, Tux, Tokyo);
- Editor multi-finestra con vista scena, gerarchia ad albero ed ispettore dei campi;
- Finestre di selezione interattiva per le risorse (texture, mesh, materiali, script, shader) e file explorer integrato.

Serializzazione dei dati:
- Parser e serializer JSON dedicato per il salvataggio e caricamento dello stato di scene e singole entità prefabbricate.

Gestione del sistema ed eccezioni:
- Meccanismo di eccezioni `try`/`catch`/`throw` basato su `setjmp`/`longjmp`;
- Sistema di logging strutturato con livelli di severità e categorie di sottosistema;
- Parsing degli argomenti da riga di comando (`argument`) e gestione dello stato di input globale (tasti, bottoni mouse, coordinate cursore e rotella).

L'intero progetto è stato sviluppato con l'obiettivo di essere il più educativo possibile:
- Tutto è sviluppato da zero, in modo da mostrare come funziona ogni passo dello sviluppo di un motore grafico e fisico;
- Le soluzioni adottate sono standard e (idealmente) semplici da capire per chi ha un po' di familiarità con altri motori (come Unity);
- Il motore è stato sviluppato per essere versatile e gestire progetti di vario tipo.

## Requisiti di Sistema

Su distribuzioni Linux (Debian/Ubuntu e derivate), puoi installare le dipendenze (GLFW3, OpenGL e libm) con:
```
sudo apt update
sudo apt install build-essential libglfw3-dev libgl1-mesa-dev
```

Quindi hai bisogno di un compilatore C (GCC o Clang vanno bene).

## Compilare

Per ottenere la repository puoi fare la `clone`:
```bash
git clone https://github.com/seggiani-luca/render2.git
```

È disponibile un `Makefile` per compilare ed eseguire il progetto:

```bash
make              # compila il progetto
make run          # compila ed esegue l'applicazione
make editor       # avvia l'editor con gizmo e BVH
make run_help     # mostra l'help dell'applicazione
make run_version  # mostra la versione dell'applicazione
make debug        # avvia GDB per il debugging
make asan         # esegue con AddressSanitizer, salvando l'output in tst/asan.txt
make clean        # rimuove gli oggetti compilati e l'eseguibile
```

È inoltre possibile personalizzare l'esecuzione tramite variabili:

```bash
make run ARGS="..."                  # passa argomenti aggiuntivi
make run SCENE=dat/scene/foo.json    # seleziona la scena da caricare
make editor SCENE=dat/scene/foo.json # apre l'editor su una scena
```

## Struttura

L'idea è che puoi fare la `clone` dell'intera repository render2, ed usare la directory madre come base per il tuo progetto.

L'organizzazione che è stata adottata in fase di sviluppo è la seguente:
```
├── dat                # asset (texture, mesh, ecc...)
│   ├── entity         # entità serializzate (.json)
│   ├── material       # materiali PBR (.mtl)
│   ├── model          # modelli (.obj)
│   ├── scene          # scene serializzate (.json)
│   ├── script         # script Scheme/Lisp (.scm)
│   │   └── include    # include e libreria di base per script (lib.scm)
│   ├── shader         # shader frag e vert (.glsl)
│   │   ├── include    # include e funzioni comuni per shader (lib.glsl)
│   │   └── internal   # shader interni (skybox, shadow map, gizmo)
│   └── texture        # texture (.tga anche RLE, .hdr) e cubemap
├── lib                # librerie e componenti disaccoppiati
│   ├── glad           # libreria GLAD
│   ├── gui            # toolkit GUI dedicato con temi e widget
│   ├── json           # motore di serializzazione/deserializzazione JSON dedicato
│   └── window         # wrapper finestre OpenGL su GLFW
├── src                # codice sorgente
│   ├── arena          # allocatore di memoria bump/arena
│   ├── argument       # parsing degli argomenti da riga di comando
│   ├── data           # caricamento dati dal disco e tabelle dei riferimenti
│   │   ├── material   # caricamento e decodifica materiali
│   │   ├── mesh       # caricamento e decodifica mesh, submesh e upload alla GPU
│   │   ├── script     # caricamento e decodifica script
│   │   ├── shader     # caricamento, preprocessamento e compilazione shader
│   │   └── texture    # caricamento e decodifica texture (.tga e .hdr)
│   ├── editor         # interfaccia utente dell'editor
│   │   ├── hierarchy  # GUI della gerarchia delle entità
│   │   ├── inspector  # GUI dell'ispettore dei campi
│   │   ├── selector   # selettori di asset e file explorer
│   │   └── widget     # widget specializzati per l'editor
│   ├── exception      # gestione eccezioni (try/catch/throw) e logging strutturato
│   ├── gizmo          # rendering di gizmo di debug (BVH)
│   ├── input          # gestione dello stato di tastiera e mouse
│   ├── math           # libreria di algebra lineare (vettori, matrici, quaternioni, transform)
│   ├── parse          # utilità di parsing e preprocessore #include
│   ├── physics        # motore di simulazione fisica rigida
│   │   ├── collision  # broadphase, GJK, EPA e gestione manifold
│   │   ├── geometry   # manifold di contatto e politopi GJK/EPA
│   │   ├── integration# integrazione forze/velocità e tensori d'inerzia
│   │   └── solver     # solver sequenziale di impulsi, attrito e posizione
│   ├── render         # rendering PBR della scena, IBL, shadow map e skybox
│   ├── scene          # gestione delle scene (grafi di entità)
│   │   └── entity     # definizione di entità con campi polimorfi
│   ├── script         # motore di scripting Scheme/Lisp
│   │   ├── field      # binding campi entità per lo scripting
│   │   ├── lisp       # interprete Scheme/Lisp (eval, ambienti, valori)
│   │   └── math       # funzioni matematiche per lo scripting
│   ├── serial         # serializzazione e deserializzazione di scene ed entità
│   ├── spatial        # BVH dinamico, spatialMap, spatialIndex e dirt events
│   └── time           # calcolo del delta time e gestione temporale
└── tst                # soppressioni GDB/LSan, log ASan, test vari
```
