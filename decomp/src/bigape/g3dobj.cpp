// bigape\g3dobj.cpp: all the retail link kept of it is std::list<Gob *>'s
// erase(first, last), the one out-of-line member its object lists use.
// The list here is a minimal stand-in with VC7's layout and names (an
// empty allocator, then the head node and the size); VC7's own <list>
// would add unused copies of all its inline helpers to the unit.
class Gob;

namespace std {

template <class T> class allocator {
};

template <class T, class A = allocator<T> > class list {
public:
    struct _Node {
        _Node *_Next;
        _Node *_Prev;
        T _Myval;
    };

    class iterator {
    public:
        iterator(); /* declared only: makes it a class cl returns in memory */
        _Node *_Ptr;
    };

    iterator erase(iterator first, iterator last);

    A _Alval;
    _Node *_Myhead;
    unsigned int _Mysize;
};

template <class T, class A>
typename list<T, A>::iterator list<T, A>::erase(iterator first, iterator last)
{
    while (first._Ptr != last._Ptr) {
        _Node *node = first._Ptr;

        first._Ptr = node->_Next;
        if (node != _Myhead) {
            node->_Prev->_Next = node->_Next;
            node->_Next->_Prev = node->_Prev;
            operator delete(node);
            --_Mysize;
        }
    }
    return first;
}

template class list<Gob *>;

} // namespace std
