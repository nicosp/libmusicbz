# SPDX-License-Identifier: LGPL-2.1-or-later
#
# The classes of libmusicbz: those of libmusicbrainz5's C interface (its
# src/cinterface.xml), with the properties of each in the same order and
# under the same names, and where MusicBrainz's JSON answers hold each.
# generate.py makes the public header, the classes' tables and getters,
# and mb5_compat.h from it.
#
# A property is (name, kind, JSON key, more):
#   str      a string: null, absent or not a string is ""
#   int      an integer: null or absent is 0
#   dbl      a double, as int
#   flag     a JSON true is the string in more, anything else ""
#            (libmusicbrainz5 has XML's text: primary="primary", ended)
#   obj      an object of the class in more, or NULL
#   list     a list of the class in more: (class, count keys, offset key)
#   strings  a list from an array of strings, each an object of the class
#            in more whose first property is the string
#   offsets  a disc's offsets: an array of integers, numbered from 1
#   credit   an artist credit: an array of name credits
#   relations  relation lists, one for each target type, in the order of
#            their first relation
#   target   a relation's target: the URL of a URL relation, else the id
#            of the entity it is to
#   pregap   no value: what libmusicbrainz5 never filled either
#
# A list's own properties (a medium list's track count, a relation list's
# target type) come from the JSON object the array is in.

def S(name, key=None):
    return (name, 'str', key if key is not None else name, None)


def I(name, key=None):
    return (name, 'int', key if key is not None else name, None)


def D(name, key):
    return (name, 'dbl', key, None)


def F(name, key, true):
    return (name, 'flag', key, true)


def O(name, cls, key=None):
    return (name, 'obj', key if key is not None else name, cls)


def L(name, cls, key, count=None, offset=None):
    return (name, 'list', key, (cls, count, offset))


def SL(name, cls, key):
    return (name, 'strings', key, cls)


def N(name, cls):
    return (name, 'none', None, cls)


# The relations, tags and ratings most entities have.
def extras():
    return [('relationlistlist', 'relations', 'relations', None),
            L('taglist', 'tag', 'tags'),
            L('usertaglist', 'usertag', 'user-tags'),
            O('rating', 'rating'),
            O('userrating', 'userrating', 'user-rating')]


# The properties libmusicbrainz5 has no getter for, libmusicbz's own: not
# in mb5_compat.h (nor in its dump). A track's MBID, which MusicBrainz
# gives and Picard writes as MUSICBRAINZ_RELEASETRACKID.
MBZ_ONLY = {('track', 'id')}


# (lower name, C++ name, properties).  The C++ name is libmusicbrainz5's,
# whose mb5_ functions mb5_compat.h maps.
CLASSES = [
    ('alias', 'Alias', [
        S('locale'), S('text', 'name'), S('sortname', 'sort-name'),
        S('type'), F('primary', 'primary', 'primary'),
        S('begindate', 'begin'), S('enddate', 'end')]),
    ('annotation', 'Annotation', [
        S('type'), S('entity'), S('name'), S('text')]),
    ('artist', 'Artist', [
        S('id'), S('type'), S('name'), S('sortname', 'sort-name'),
        S('gender'), S('country'), S('disambiguation'),
        SL('ipilist', 'ipi', 'ipis'), O('lifespan', 'lifespan', 'life-span'),
        L('aliaslist', 'alias', 'aliases'),
        L('recordinglist', 'recording', 'recordings', 'recording-count',
          'recording-offset'),
        L('releaselist', 'release', 'releases', 'release-count',
          'release-offset'),
        L('releasegrouplist', 'releasegroup', 'release-groups',
          'release-group-count', 'release-group-offset'),
        L('labellist', 'label', 'labels', 'label-count', 'label-offset'),
        L('worklist', 'work', 'works', 'work-count', 'work-offset')]
     + extras()),
    ('artistcredit', 'ArtistCredit', [
        L('namecreditlist', 'namecredit', None)]),
    ('attribute', 'Attribute', [S('text')]),
    ('cdstub', 'CDStub', [
        S('id'), S('title'), S('artist'), S('barcode'),
        S('comment', 'disambiguation'),
        L('nonmbtracklist', 'nonmbtrack', 'tracks', 'track-count')]),
    ('collection', 'Collection', [
        S('id'), S('name'), S('editor'),
        L('releaselist', 'release', 'releases', 'release-count',
          'release-offset')]),
    ('disc', 'Disc', [
        S('id'), I('sectors'), ('offsetlist', 'offsets', 'offsets', None),
        L('releaselist', 'release', 'releases', 'release-count',
          'release-offset')]),
    ('freedbdisc', 'FreeDBDisc', [
        S('id'), S('title'), S('artist'), S('category'), S('year'),
        L('nonmbtracklist', 'nonmbtrack', 'tracks', 'track-count')]),
    ('ipi', 'IPI', [S('ipi')]),
    ('isrc', 'ISRC', [
        S('id', 'isrc'),
        L('recordinglist', 'recording', 'recordings', 'recording-count',
          'recording-offset')]),
    ('iswc', 'ISWC', [S('iswc')]),
    ('label', 'Label', [
        S('id'), S('type'), S('name'), S('sortname', 'sort-name'),
        I('labelcode', 'label-code'), SL('ipilist', 'ipi', 'ipis'),
        S('disambiguation'), S('country'),
        O('lifespan', 'lifespan', 'life-span'),
        L('aliaslist', 'alias', 'aliases'),
        L('releaselist', 'release', 'releases', 'release-count',
          'release-offset')]
     + extras()),
    ('labelinfo', 'LabelInfo', [
        S('catalognumber', 'catalog-number'), O('label', 'label')]),
    ('lifespan', 'Lifespan', [
        S('begin'), S('end'), F('ended', 'ended', 'true')]),
    ('medium', 'Medium', [
        S('title'), I('position'), S('format'),
        L('disclist', 'disc', 'discs', 'disc-count'),
        L('tracklist', 'track', 'tracks', 'track-count', 'track-offset')]),
    ('message', 'Message', [S('text')]),
    # What a query gives: query.c puts the entity looked up, or the lists
    # of a search or a browse, in it.
    ('metadata', 'Metadata', [
        S('xmlns', ''), S('xmlnsext', ''), S('generator', ''),
        S('created'),
        O('artist', 'artist', ''), O('release', 'release', ''),
        O('releasegroup', 'releasegroup', ''),
        O('recording', 'recording', ''), O('label', 'label', ''),
        O('work', 'work', ''), N('puid', 'puid'), O('isrc', 'isrc', ''),
        O('disc', 'disc', ''),
        L('labelinfolist', 'labelinfo', 'label-info'),
        O('rating', 'rating', ''), O('userrating', 'userrating', ''),
        O('collection', 'collection', ''),
        L('artistlist', 'artist', 'artists', ['artist-count', 'count'],
          ['artist-offset', 'offset']),
        L('releaselist', 'release', 'releases', ['release-count', 'count'],
          ['release-offset', 'offset']),
        L('releasegrouplist', 'releasegroup', 'release-groups',
          ['release-group-count', 'count'],
          ['release-group-offset', 'offset']),
        L('recordinglist', 'recording', 'recordings',
          ['recording-count', 'count'], ['recording-offset', 'offset']),
        L('labellist', 'label', 'labels', ['label-count', 'count'],
          ['label-offset', 'offset']),
        L('worklist', 'work', 'works', ['work-count', 'count'],
          ['work-offset', 'offset']),
        L('isrclist', 'isrc', 'isrcs', ['isrc-count', 'count'],
          ['isrc-offset', 'offset']),
        L('annotationlist', 'annotation', 'annotations',
          ['annotation-count', 'count'], ['annotation-offset', 'offset']),
        L('cdstublist', 'cdstub', 'cdstubs', ['cdstub-count', 'count'],
          ['cdstub-offset', 'offset']),
        N('freedbdisclist', 'freedbdisc'),
        L('taglist', 'tag', 'tags', ['tag-count', 'count'],
          ['tag-offset', 'offset']),
        L('usertaglist', 'usertag', 'user-tags'),
        L('collectionlist', 'collection', 'collections',
          ['collection-count', 'count'], ['collection-offset', 'offset']),
        O('cdstub', 'cdstub', ''), O('message', 'message', '')]),
    ('namecredit', 'NameCredit', [
        S('joinphrase'), S('name'), O('artist', 'artist')]),
    ('nonmbtrack', 'NonMBTrack', [S('title'), S('artist'), I('length')]),
    ('offset', 'Offset', [I('position'), I('offset')]),
    ('puid', 'PUID', [S('id'), N('recordinglist', 'recording')]),
    ('rating', 'Rating', [
        I('votescount', 'votes-count'), D('rating', 'value')]),
    ('recording', 'Recording', [
        S('id'), S('title'), I('length'), S('disambiguation'),
        ('artistcredit', 'credit', 'artist-credit', None),
        L('releaselist', 'release', 'releases', 'release-count',
          'release-offset'),
        N('puidlist', 'puid'), SL('isrclist', 'isrc', 'isrcs')]
     + extras()),
    ('relation', 'Relation', [
        S('type'), ('target', 'target', None, None), S('direction'),
        SL('attributelist', 'attribute', 'attributes'), S('begin'),
        S('end'), F('ended', 'ended', 'true'), O('artist', 'artist'),
        O('release', 'release'),
        O('releasegroup', 'releasegroup', 'release_group'),
        O('recording', 'recording'), O('label', 'label'),
        O('work', 'work')]),
    ('release', 'Release', [
        S('id'), S('title'), S('status'), S('quality'),
        S('disambiguation'), S('packaging'),
        O('textrepresentation', 'textrepresentation', 'text-representation'),
        ('artistcredit', 'credit', 'artist-credit', None),
        O('releasegroup', 'releasegroup', 'release-group'), S('date'),
        S('country'), S('barcode'), S('asin'),
        L('labelinfolist', 'labelinfo', 'label-info'),
        L('mediumlist', 'medium', 'media'),
        ('relationlistlist', 'relations', 'relations', None),
        L('collectionlist', 'collection', 'collections')]),
    ('releasegroup', 'ReleaseGroup', [
        S('id'), S('primarytype', 'primary-type'), S('title'),
        S('disambiguation'), S('firstreleasedate', 'first-release-date'),
        ('artistcredit', 'credit', 'artist-credit', None),
        L('releaselist', 'release', 'releases', 'release-count',
          'release-offset')]
     + extras()
     + [SL('secondarytypelist', 'secondarytype', 'secondary-types')]),
    ('secondarytype', 'SecondaryType', [S('secondarytype')]),
    ('tag', 'Tag', [I('count'), S('name')]),
    ('textrepresentation', 'TextRepresentation', [
        S('language'), S('script')]),
    ('track', 'Track', [
        I('position'), S('title'), O('recording', 'recording'),
        I('length'), ('artistcredit', 'credit', 'artist-credit', None),
        S('number'), S('id')]),
    ('userrating', 'UserRating', [I('userrating', 'value')]),
    ('usertag', 'UserTag', [S('name')]),
    ('work', 'Work', [
        S('id'), S('type'), S('title'),
        ('artistcredit', 'credit', 'artist-credit', None),
        SL('iswclist', 'iswc', 'iswcs'), S('disambiguation'),
        L('aliaslist', 'alias', 'aliases')]
     + extras()
     + [S('language')]),
]

# The lists: (item class, C++ name, the list's own properties, which come
# from the JSON object holding the array).  A relation list's target type
# is its relations'.
LISTS = [
    ('alias', 'Alias', []),
    ('annotation', 'Annotation', []),
    ('artist', 'Artist', []),
    ('attribute', 'Attribute', []),
    ('cdstub', 'CDStub', []),
    ('collection', 'Collection', []),
    ('disc', 'Disc', []),
    ('freedbdisc', 'FreeDBDisc', []),
    ('ipi', 'IPI', []),
    ('isrc', 'ISRC', []),
    ('iswc', 'ISWC', []),
    ('label', 'Label', []),
    ('labelinfo', 'LabelInfo', []),
    ('medium', 'Medium', [I('trackcount', 'track-count')]),
    ('namecredit', 'NameCredit', []),
    ('nonmbtrack', 'NonMBTrack', []),
    ('offset', 'Offset', []),
    ('puid', 'PUID', []),
    ('recording', 'Recording', []),
    ('relation', 'Relation', [S('targettype', '')]),
    ('relationlist', 'RelationList', []),
    ('release', 'Release', []),
    ('releasegroup', 'ReleaseGroup', []),
    ('secondarytype', 'SecondaryType', []),
    ('tag', 'Tag', []),
    ('track', 'Track', []),
    ('usertag', 'UserTag', []),
    ('work', 'Work', []),
]
