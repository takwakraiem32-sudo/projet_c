#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CAPMAX 1000   /* pas de ';' dans un #define */

/* ---------- Définition d'une voiture ---------- */
typedef struct voiture {          /* le tag "voiture" est nécessaire pour struct voiture* */
    char matricule[100];
    char etat[100];
    struct voiture *suivant;
} voiture;

/* ---------- File d'attente (FIFO) ---------- */
typedef struct {
    voiture *tete;
    voiture *queue;
    int taille;
} fileattente;

/* ---------- Parking (pile LIFO) ---------- */
typedef struct {
    voiture *sommet;
    int capacite;                 /* nombre de places libres */
} parking;

/* ---------- Historique de stationnement (liste chaînée) ---------- */
typedef struct histo_noeud {
    char matricule[100];
    time_t date_entree;           /* moment de la demande d'entrée */
    time_t date_arrivee;          /* 0 = pas encore stationnée */
    time_t date_depart;           /* 0 = pas encore partie */
    int a_attendu;                /* 1 si la voiture est passée par la file */
    char etat[100];
    struct histo_noeud *suivant;
} histo_noeud;

typedef struct {
    histo_noeud *tete;
    histo_noeud *queue;
} historique_stationnement;

/* =================== Initialisations =================== */
void initparking(parking *p) {
    p->sommet = NULL;
    p->capacite = CAPMAX;
}

void initfileattente(fileattente *f) {
    f->tete = NULL;
    f->queue = NULL;
    f->taille = 0;
}

void inithistorique(historique_stationnement *h) {
    h->tete = NULL;
    h->queue = NULL;
}

/* =================== Outils =================== */
voiture *creervoiture(const char *matricule, const char *etat) {
    voiture *v = malloc(sizeof(voiture));
    if (!v) { perror("malloc"); exit(EXIT_FAILURE); }
    strcpy(v->matricule, matricule);
    strcpy(v->etat, etat);
    v->suivant = NULL;
    return v;
}

void afficher_date(time_t t) {
    if (t == 0) { printf("-"); return; }
    char buf[30];
    strftime(buf, sizeof(buf), "%d/%m/%Y %H:%M:%S", localtime(&t));
    printf("%s", buf);
}

/* =================== Historique =================== */
/* Ajoute une nouvelle entrée dans l'historique */
void historique(historique_stationnement *h, const char *matricule, const char *etat) {
    histo_noeud *n = malloc(sizeof(histo_noeud));
    if (!n) { perror("malloc"); exit(EXIT_FAILURE); }
    strcpy(n->matricule, matricule);
    strcpy(n->etat, etat);
    n->date_entree = time(NULL);
    n->date_arrivee = (strcmp(etat, "stationne") == 0) ? n->date_entree : 0;
    n->date_depart = 0;
    n->a_attendu = (strcmp(etat, "en attente") == 0);
    n->suivant = NULL;
    if (h->queue) h->queue->suivant = n; else h->tete = n;
    h->queue = n;
}

/* Cherche la dernière entrée active (non "sorti"/"annule") d'une voiture */
histo_noeud *histo_trouver(historique_stationnement *h, const char *matricule) {
    histo_noeud *res = NULL;
    for (histo_noeud *n = h->tete; n; n = n->suivant)
        if (strcmp(n->matricule, matricule) == 0 &&
            strcmp(n->etat, "sorti") != 0 && strcmp(n->etat, "annule") != 0)
            res = n;
    return res;
}

void histo_maj(historique_stationnement *h, const char *matricule, const char *etat) {
    histo_noeud *n = histo_trouver(h, matricule);
    if (!n) return;
    strcpy(n->etat, etat);
    if (strcmp(etat, "stationne") == 0) n->date_arrivee = time(NULL);
    else if (strcmp(etat, "sorti") == 0 || strcmp(etat, "annule") == 0)
        n->date_depart = time(NULL);
}

void afficherhistorique(historique_stationnement *h) {
    printf("\n--- Historique ---\n");
    if (!h->tete) { printf("(vide)\n"); return; }
    for (histo_noeud *n = h->tete; n; n = n->suivant) {
        printf("%-12s | %-10s | arrivee: ", n->matricule, n->etat);
        afficher_date(n->date_arrivee);
        printf(" | depart: ");
        afficher_date(n->date_depart);
        printf("\n");
    }
}

/* =================== Module statistiques =================== */
typedef struct {
    int total;               /* nombre total de demandes d'entrée */
    int stationnes;          /* actuellement dans le parking */
    int en_attente;          /* actuellement dans la file */
    int sortis;              /* ayant quitté le parking */
    int annules;             /* ayant abandonné la file */
    int ayant_attendu;       /* passées au moins une fois par la file */
    double taux_occupation;  /* en % */
    double duree_moyenne;    /* durée de stationnement (s), voitures sorties */
    double duree_min;
    double duree_max;
    double attente_moyenne;  /* temps d'attente moyen (s) */
} statistiques;

void afficher_duree(double sec) {
    long s = (long)sec;
    printf("%ldh %02ldmin %02lds", s / 3600, (s % 3600) / 60, s % 60);
}

statistiques calculerstatistiques(parking *p, fileattente *f, historique_stationnement *h) {
    statistiques st = {0};
    double somme_duree = 0, somme_attente = 0;
    int nb_duree = 0, nb_attente = 0;

    for (histo_noeud *n = h->tete; n; n = n->suivant) {
        st.total++;
        if (strcmp(n->etat, "stationne") == 0) st.stationnes++;
        else if (strcmp(n->etat, "en attente") == 0) st.en_attente++;
        else if (strcmp(n->etat, "sorti") == 0) st.sortis++;
        else if (strcmp(n->etat, "annule") == 0) st.annules++;

        if (n->a_attendu) st.ayant_attendu++;

        /* temps d'attente : seulement si la voiture a fini par se garer */
        if (n->a_attendu && n->date_arrivee != 0) {
            somme_attente += difftime(n->date_arrivee, n->date_entree);
            nb_attente++;
        }
        /* durée de stationnement : seulement pour les voitures sorties */
        if (strcmp(n->etat, "sorti") == 0 && n->date_arrivee != 0) {
            double d = difftime(n->date_depart, n->date_arrivee);
            somme_duree += d;
            if (nb_duree == 0 || d < st.duree_min) st.duree_min = d;
            if (nb_duree == 0 || d > st.duree_max) st.duree_max = d;
            nb_duree++;
        }
    }
    st.taux_occupation = 100.0 * (CAPMAX - p->capacite) / CAPMAX;
    st.duree_moyenne = nb_duree ? somme_duree / nb_duree : 0;
    st.attente_moyenne = nb_attente ? somme_attente / nb_attente : 0;
    (void)f;
    return st;
}

void afficherstatistiques(parking *p, fileattente *f, historique_stationnement *h) {
    statistiques st = calculerstatistiques(p, f, h);

    printf("\n========== STATISTIQUES ==========\n");
    printf("Demandes d'entree au total : %d\n", st.total);
    printf("Voitures dans le parking   : %d\n", st.stationnes);
    printf("Voitures en attente        : %d\n", st.en_attente);
    printf("Voitures sorties           : %d\n", st.sortis);
    printf("Attentes annulees          : %d\n", st.annules);
    printf("Places libres / capacite   : %d / %d\n", p->capacite, CAPMAX);
    printf("Taux d'occupation          : %.1f %%\n", st.taux_occupation);
    if (st.total > 0)
        printf("Voitures passees par la file : %d (%.1f %%)\n",
               st.ayant_attendu, 100.0 * st.ayant_attendu / st.total);
    if (st.sortis > 0) {
        printf("Duree moyenne de stationnement : "); afficher_duree(st.duree_moyenne); printf("\n");
        printf("Duree minimale                 : "); afficher_duree(st.duree_min);     printf("\n");
        printf("Duree maximale                 : "); afficher_duree(st.duree_max);     printf("\n");
    } else {
        printf("Duree de stationnement : aucune voiture sortie pour l'instant\n");
    }
    if (st.ayant_attendu > 0) {
        printf("Temps d'attente moyen          : "); afficher_duree(st.attente_moyenne); printf("\n");
    }
}

/* Recherche : historique d'une voiture précise */
void statvoiture(historique_stationnement *h, const char *matricule) {
    int nb = 0;
    printf("\n--- Historique de %s ---\n", matricule);
    for (histo_noeud *n = h->tete; n; n = n->suivant) {
        if (strcmp(n->matricule, matricule) != 0) continue;
        nb++;
        printf("#%d | %-10s | arrivee: ", nb, n->etat);
        afficher_date(n->date_arrivee);
        printf(" | depart: ");
        afficher_date(n->date_depart);
        if (n->date_arrivee && n->date_depart) {
            printf(" | duree: ");
            afficher_duree(difftime(n->date_depart, n->date_arrivee));
        }
        printf("\n");
    }
    if (nb == 0) printf("Aucune entree pour ce matricule.\n");
    else printf("Nombre de passages : %d\n", nb);
}

/* =================== File d'attente =================== */
void ajoutervoitureF(fileattente *f, voiture *v) {       /* enfiler */
    v->suivant = NULL;
    if (f->queue) f->queue->suivant = v; else f->tete = v;
    f->queue = v;
    f->taille++;
}

/* Retire et renvoie la première voiture de la file (NULL si vide) */
voiture *supprimervoitureF(fileattente *f) {             /* défiler */
    if (!f->tete) return NULL;
    voiture *v = f->tete;
    f->tete = v->suivant;
    if (!f->tete) f->queue = NULL;
    v->suivant = NULL;
    f->taille--;
    return v;
}

/* Retire une voiture précise de la file (annulation). Renvoie 1 si trouvée */
int annulerattente(fileattente *f, const char *matricule) {
    voiture *prec = NULL, *cur = f->tete;
    while (cur && strcmp(cur->matricule, matricule) != 0) {
        prec = cur;
        cur = cur->suivant;
    }
    if (!cur) return 0;
    if (prec) prec->suivant = cur->suivant; else f->tete = cur->suivant;
    if (cur == f->queue) f->queue = prec;
    f->taille--;
    free(cur);
    return 1;
}

void afficherfile(fileattente *f) {
    printf("\n--- File d'attente (%d) ---\n", f->taille);
    if (!f->tete) { printf("(vide)\n"); return; }
    for (voiture *v = f->tete; v; v = v->suivant)
        printf("%s [%s]\n", v->matricule, v->etat);
}

/* =================== Parking =================== */
/* Ajoute une voiture : au parking s'il reste de la place, sinon dans la file */
void ajoutervoitureP(parking *p, fileattente *f, historique_stationnement *h, const char *matricule) {
    if (p->capacite == 0) {
        printf("Aucune place n'est disponible ! %s est mise en attente.\n", matricule);
        voiture *v = creervoiture(matricule, "en attente");
        ajoutervoitureF(f, v);
        historique(h, matricule, "en attente");
    } else {
        voiture *nouvelle = creervoiture(matricule, "stationne");
        nouvelle->suivant = p->sommet;     /* empilement */
        p->sommet = nouvelle;
        p->capacite--;
        historique(h, matricule, "stationne");
        printf("%s stationnee.\n", matricule);
    }
}

/* Fait sortir une voiture du parking (pile : on dégage celles qui bloquent,
   puis on les remet), et fait entrer la première voiture de la file si elle existe. */
void supprimervoitureP(parking *p, fileattente *f, historique_stationnement *h, const char *matricule) {
    voiture *temp = NULL;       /* pile temporaire pour les voitures qui bloquent */
    voiture *cible = NULL;

    while (p->sommet) {
        voiture *v = p->sommet;
        p->sommet = v->suivant;
        if (strcmp(v->matricule, matricule) == 0) { cible = v; break; }
        v->suivant = temp;      /* on la met de côté */
        temp = v;
    }
    /* on remet les voitures déplacées dans leur ordre d'origine */
    while (temp) {
        voiture *v = temp;
        temp = temp->suivant;
        v->suivant = p->sommet;
        p->sommet = v;
    }

    if (!cible) {
        printf("Voiture %s introuvable dans le parking.\n", matricule);
        return;
    }

    histo_maj(h, matricule, "sorti");
    free(cible);
    p->capacite++;
    printf("%s est sortie du parking.\n", matricule);

    /* une place s'est libérée : on fait entrer la première voiture en attente */
    voiture *attente = supprimervoitureF(f);
    if (attente) {
        attente->suivant = p->sommet;
        strcpy(attente->etat, "stationne");
        p->sommet = attente;
        p->capacite--;
        histo_maj(h, attente->matricule, "stationne");
        printf("%s quitte la file d'attente et se gare.\n", attente->matricule);
    }
}

void afficherparking(parking *p) {
    printf("\n--- Parking (places libres : %d) ---\n", p->capacite);
    if (!p->sommet) { printf("(vide)\n"); return; }
    for (voiture *v = p->sommet; v; v = v->suivant)
        printf("%s [%s]\n", v->matricule, v->etat);
}

/* =================== Libération mémoire =================== */
void liberer(parking *p, fileattente *f, historique_stationnement *h) {
    while (p->sommet) { voiture *v = p->sommet; p->sommet = v->suivant; free(v); }
    voiture *v;
    while ((v = supprimervoitureF(f)) != NULL) free(v);
    while (h->tete) { histo_noeud *n = h->tete; h->tete = n->suivant; free(n); }
    h->queue = NULL;
}

/* =================== Programme principal =================== */
int main(void) {
    parking p;
    fileattente f;
    historique_stationnement h;
    char mat[100];
    int choix;

    initparking(&p);
    initfileattente(&f);
    inithistorique(&h);

    do {
        printf("\n===== GESTION DU PARKING =====\n"
               "1. Entrer une voiture\n"
               "2. Sortir une voiture\n"
               "3. Annuler une voiture en attente\n"
               "4. Afficher le parking\n"
               "5. Afficher la file d'attente\n"
               "6. Afficher l'historique\n"
               "7. Statistiques globales\n"
               "8. Historique d'une voiture\n"
               "0. Quitter\n"
               "Choix : ");
        if (scanf("%d", &choix) != 1) break;

        switch (choix) {
            case 1:
                printf("Matricule : "); scanf("%99s", mat);
                ajoutervoitureP(&p, &f, &h, mat);
                break;
            case 2:
                printf("Matricule : "); scanf("%99s", mat);
                supprimervoitureP(&p, &f, &h, mat);
                break;
            case 3:
                printf("Matricule : "); scanf("%99s", mat);
                if (annulerattente(&f, mat)) {
                    histo_maj(&h, mat, "annule");
                    printf("%s retiree de la file.\n", mat);
                } else printf("%s n'est pas dans la file.\n", mat);
                break;
            case 4: afficherparking(&p); break;
            case 5: afficherfile(&f); break;
            case 6: afficherhistorique(&h); break;
            case 7: afficherstatistiques(&p, &f, &h); break;
            case 8:
                printf("Matricule : "); scanf("%99s", mat);
                statvoiture(&h, mat);
                break;
            case 0: break;
            default: printf("Choix invalide.\n");
        }
    } while (choix != 0);

    liberer(&p, &f, &h);
    return 0;
}