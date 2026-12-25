# Agentes · Arkham Origins

Antes de editar, leia o [guia do mod](README.md) e o [registro compartilhado dos quatro Arkham](https://github.com/Engrenagens-do-Passado/helen-gamehook/blob/main/docs/arkham-handoff.md). Consulte o grupo `helenhook` no Graphiti. Confira o estado do Git, a revisão integrada e as alterações dos outros agentes antes de editar e novamente antes de publicar.

## Cuidados deste jogo

A edição Steam 243683 usa Win32 e D3D9 em single player. O renderizador também atende o [City](https://github.com/Engrenagens-do-Passado/batman-ac). Mantenha a prévia do City restrita à edição correspondente. Preserve o HUD original em caso de dúvida.

Ao alterar o painel, cubra os dois jogos, inglês e PT-BR, troca de falas e limpeza. Para Origins use Blackgate como referência. Separe os testes do painel, a leitura das preferências e o que foi efetivamente visto na campanha.

## Trabalho compartilhado

- Peça feedback antes de mudanças de arquitetura. Priorize acessibilidade e conforto visual. Valide o jogo somente no Linux com Proton em cópia isolada, sem alterar a instalação da Steam.
- Regenere os dados a partir dos arquivos locais. Extraia legendas em C# e preserve incertezas. Não invente textos ou falantes. Mantenha assets, binários, bancos, deltas, relatórios e capturas fora do Git.
- Registre decisões, testes, falhas e próximo passo na documentação do mod e no Graphiti. Atualize estas instruções quando uma orientação durável mudar. Indique revisão e ambiente, separe evidência estática de teste real e confirme a indexação. Se o serviço estiver indisponível, deixe a pendência explícita.
- Preserve as edições dos demais agentes. Ao integrar, atualize a referência do submódulo e o registro do HelenHook após publicar o commit do mod.
