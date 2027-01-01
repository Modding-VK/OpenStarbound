# Reparação da lista de blocos livres

## Objectivo

Um ficheiro BTree (`.world`, `.shipworld` ou `universe.chunks`) podia abrir e
ler o conteúdo com a lista de blocos livres danificada, e falhar todas as
gravações seguintes. A abertura passa a reconstruir essa lista quando a árvore
ainda se lê. Se a árvore também não se lê, ou se a lista não puder ser
reconstruída com segurança, a abertura é recusada.

## Compatibilidade

- Saves com a lista intacta abrem como antes. A abertura percorre a árvore e a
  lista; não reescreve o ficheiro.
- Saves com a lista danificada e a árvore intacta são copiados para
  `<ficheiro>.fail` e a lista é gravada em blocos novos, pelo mesmo caminho de
  commit que só troca a raiz depois de a lista nova estar escrita.
- A cópia `.fail` fica ao lado do ficheiro. Uma cópia já existente não é
  substituída.
- Mods e o protocolo de rede não mudam. O formato do ficheiro continua
  `BTreeDB5`.
- Um dispositivo só de leitura com a lista danificada é recusado na abertura.

## Evidência

O teste `BTreeDatabaseTest.DamagedFreeListSavesAgainOrRefusesToOpen` danifica o
marcador do bloco cabeça da lista, volta a abrir o ficheiro, grava uma chave
nova e confirma que a chave ficou gravada e que a contagem de blocos fecha.
