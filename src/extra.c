/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * What is not a getter: media by disc ID, and every entity's extension
 * attributes and elements.
 */
#include <string.h>

#include <musicbz/musicbz.h>

#include "classes.h"
#include "node.h"

bool mbz_medium_contains_discid(const mbz_medium *medium, const char *discid)
{
    if (!medium || !discid)
        return false;
    const mbz_disc_list *discs = mbz_medium_get_disclist(medium);
    char id[128];
    for (int i = 0; i < mbz_disc_list_size(discs); i++) {
        const mbz_disc *disc = mbz_disc_list_item(discs, i);
        int n = mbz_disc_get_id(disc, id, sizeof(id));
        if (n < (int)sizeof(id) && strcmp(id, discid) == 0)
            return true;
    }
    return false;
}

mbz_medium_list *mbz_release_media_matching_discid(const mbz_release *release,
                                                   const char *discid)
{
    if (!release)
        return NULL;
    mbz_node *list = mbz_node_new(&mbz_class_medium_list);
    if (!list)
        return NULL;
    const mbz_medium_list *media = mbz_release_get_mediumlist(release);
    for (int i = 0; i < mbz_medium_list_size(media); i++) {
        const mbz_medium *medium = mbz_medium_list_item(media, i);
        if (!mbz_medium_contains_discid(medium, discid))
            continue;
        mbz_node *copy = mbz_node_clone((const mbz_node *)medium);
        if (!copy || !mbz_node_append(list, copy)) {
            mbz_node_free(list);
            return NULL;
        }
    }
    list->count = list->n_items;
    return (mbz_medium_list *)list;
}

static const mbz_pair *pair(const mbz_pair *pairs, int n, int item)
{
    return pairs && item >= 0 && item < n ? &pairs[item] : NULL;
}

int mbz_entity_ext_attributes_size(const mbz_entity *entity)
{
    const mbz_node *node = (const mbz_node *)entity;
    return node ? node->n_ext_attributes : 0;
}

int mbz_entity_ext_attribute_name(const mbz_entity *entity, int item, char *str,
                                  int len)
{
    const mbz_node *node = (const mbz_node *)entity;
    const mbz_pair *p =
        node ? pair(node->ext_attributes, node->n_ext_attributes, item) : NULL;
    return mbz_copy_str(p ? p->name : NULL, str, len);
}

int mbz_entity_ext_attribute_value(const mbz_entity *entity, int item,
                                   char *str, int len)
{
    const mbz_node *node = (const mbz_node *)entity;
    const mbz_pair *p =
        node ? pair(node->ext_attributes, node->n_ext_attributes, item) : NULL;
    return mbz_copy_str(p ? p->value : NULL, str, len);
}

int mbz_entity_ext_elements_size(const mbz_entity *entity)
{
    const mbz_node *node = (const mbz_node *)entity;
    return node ? node->n_ext_elements : 0;
}

int mbz_entity_ext_element_name(const mbz_entity *entity, int item, char *str,
                                int len)
{
    const mbz_node *node = (const mbz_node *)entity;
    const mbz_pair *p =
        node ? pair(node->ext_elements, node->n_ext_elements, item) : NULL;
    return mbz_copy_str(p ? p->name : NULL, str, len);
}

int mbz_entity_ext_element_value(const mbz_entity *entity, int item, char *str,
                                 int len)
{
    const mbz_node *node = (const mbz_node *)entity;
    const mbz_pair *p =
        node ? pair(node->ext_elements, node->n_ext_elements, item) : NULL;
    return mbz_copy_str(p ? p->value : NULL, str, len);
}
